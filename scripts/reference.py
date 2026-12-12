"""Run a local PUAE arm64 core and save a title frame or a bootstrap breakpoint."""

import argparse
import ctypes as C
import hashlib
import json
from pathlib import Path
import struct
import zlib

PUAE_CAPTURE_SHA256 = "2866660c059537853c2d68d609272d86b97818498bce2e1b5b25df25d9e84928"
BOOTSTRAP_RTS = 0x02003A
RELOCATED_HUNKS = ((0x021000, 166676), (0x04A000, 40808), (0x055000, 4))
SYSTEM_DIRECTORY = 9
SET_PIXEL_FORMAT = 10
GET_VARIABLE = 15
SET_VARIABLES = 16
GET_VARIABLE_UPDATE = 17
GET_LOG_INTERFACE = 27
GET_SAVE_DIRECTORY = 31
SYSTEM_RAM = 2


class Variable(C.Structure):
    _fields_ = [("key", C.c_char_p), ("value", C.c_char_p)]


class Game(C.Structure):
    _fields_ = [("path", C.c_char_p), ("data", C.c_void_p),
                ("size", C.c_size_t), ("meta", C.c_char_p)]


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))


def save_png(path, data, width, height, pitch, pixel_format):
    bpp = 4 if pixel_format == 1 else 2
    source = C.string_at(data, pitch * height)
    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            offset = y * pitch + x * bpp
            pixel = int.from_bytes(source[offset:offset + bpp], "little")
            if pixel_format == 1:  # XRGB8888
                rows.extend([(pixel >> 16) & 255, (pixel >> 8) & 255, pixel & 255])
            elif pixel_format == 2:  # RGB565
                rows.extend([(pixel >> 11) * 255 // 31, ((pixel >> 5) & 63) * 255 // 63,
                             (pixel & 31) * 255 // 31])
            else:  # 0RGB1555
                rows.extend([((pixel >> 10) & 31) * 255 // 31, ((pixel >> 5) & 31) * 255 // 31,
                             (pixel & 31) * 255 // 31])
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    path.write_bytes(png + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def install_capture(core, out, frame_number):
    """Hook the RTS dispatcher in the identified PUAE core while the fixture runs."""
    core.retro_get_memory_data.restype = C.c_void_p
    registers = (C.c_uint32 * 21).in_dll(core, "regs")
    tables = [(C.c_void_p * 65536).in_dll(core, name)
              for name in ("cpufunctbl", "cpufunctbl_noret")]
    opcode = 0x4E75
    handler = C.CFUNCTYPE(C.c_uint32, C.c_uint32)
    wrappers = []
    captures = []

    def wrap(original):
        @handler
        def rts(value):
            pc = (registers[16] + registers[18] - registers[20]) & 0xFFFFFFFF
            if pc != BOOTSTRAP_RTS or captures:
                return original(value)
            memory = core.retro_get_memory_data(SYSTEM_RAM)
            d_and_a = list(registers[:16])
            sp = d_and_a[15]
            chip_size = core.retro_get_memory_size(SYSTEM_RAM)
            if not memory or sp < 64 or sp + 64 > chip_size:
                return original(value)
            if any(address + size > chip_size for address, size in RELOCATED_HUNKS):
                return original(value)
            target = int.from_bytes(C.string_at(memory + sp, 4), "big")
            if target != RELOCATED_HUNKS[0][0]:
                return original(value)
            for address, size in RELOCATED_HUNKS:
                (out / f"capture-{address:06x}.bin").write_bytes(C.string_at(memory + address, size))
            (out / "capture-stack.bin").write_bytes(C.string_at(memory + sp - 64, 128))
            result = original(value)
            next_pc = (registers[16] + registers[18] - registers[20]) & 0xFFFFFFFF
            print(f"frame={frame_number()} pc={pc:06x} next_pc={next_pc:06x} sp={sp:06x}")
            for index in range(8):
                print(f"D{index}={d_and_a[index]:08x} A{index}={d_and_a[index + 8]:08x}")
            captures.append(next_pc)
            return result
        return rts

    for table in tables:
        original = table[opcode]
        if original:
            callback = wrap(handler(original))
            wrappers.append((table, original, callback))
            table[opcode] = C.cast(callback, C.c_void_p).value

    def restore():
        for table, original, _ in wrappers:
            table[opcode] = original

    return captures, restore



def install_launch_trace(core, out, frame_number):
    """Trace the WHDLoad run using signatures from the local executable hunks."""
    core.memory_get_real_address.restype = C.c_void_p
    registers = (C.c_uint32 * 21).in_dll(core, "regs")
    handler = C.CFUNCTYPE(C.c_uint32, C.c_uint32)
    tables = [(C.c_void_p * 65536).in_dll(core, name)
              for name in ("cpufunctbl", "cpufunctbl_noret")]
    callbacks = []
    parent = None
    loads = set()
    overlay_entered = False
    parent_calls = set()
    party_entry = None
    party_read_address = None

    def read(address, size):
        if 0 <= address < 0x1000000 and core.memory_valid_address(address, size):
            return C.string_at(core.memory_get_real_address(address), size)
        return b""

    def record(event, address, detail=""):
        print(f"frame={frame_number()} pc={address:06x} {event} {detail}".rstrip(), flush=True)

    def wrap(original, opcode):
        @handler
        def dispatch(value):
            nonlocal parent, overlay_entered, party_entry, party_read_address
            pc = (registers[16] + registers[18] - registers[20]) & 0xFFFFFFFF
            if opcode == 0x4EFA:
                signature = read(pc, 10)
                if parent is None and signature == bytes.fromhex("4efa28a04e55fff848e7"):
                    parent = pc
                    data_link = int.from_bytes(read(pc - 4, 4), "big")
                    data = data_link * 4 + 4
                    bss_link = int.from_bytes(read(data - 4, 4), "big")
                    record("BlackCrypt entry", pc, f"data={data:06x} bss={bss_link * 4 + 4:06x}")
                    print(" ".join(f"D{i}={registers[i]:08x} A{i}={registers[8 + i]:08x}"
                                   for i in range(8)), flush=True)
                    (out / "blackcrypt-code.bin").write_bytes(read(pc, 12496))
                    (out / "blackcrypt-data.bin").write_bytes(read(data, 360))
                    (out / "blackcrypt-cli-args.bin").write_bytes(read(registers[8], min(registers[0], 4096)))
                if party_entry is None and signature == bytes.fromhex("4efa41f04e55fffc2b4e"):
                    party_entry = pc
                    data = int.from_bytes(read(pc - 4, 4), "big") * 4 + 4
                    bss = int.from_bytes(read(data - 4, 4), "big") * 4 + 4
                    record("bcdfp entry", pc, f"data={data:06x} bss={bss:06x}")
                    print(" ".join(f"D{i}={registers[i]:08x} A{i}={registers[8 + i]:08x}"
                                   for i in range(8)), flush=True)
                    (out / "bcdfp-code.bin").write_bytes(read(pc, 22032))
                    (out / "bcdfp-data.bin").write_bytes(read(data, 3724))
            elif opcode == 0x4EAE:
                instruction = read(pc, 4)
                if parent is not None and not overlay_entered and parent <= pc < parent + 12496:
                    vector = int.from_bytes(instruction[2:], "big", signed=True)
                    library_base = registers[14]
                    marker = (pc, library_base, vector)
                    if marker not in parent_calls:
                        parent_calls.add(marker)
                        detail = f"offset=0x{pc - parent:04x} A6={library_base:06x} vector={vector}"
                        if vector in (-408, -552):
                            name = read(registers[9], 32).split(b"\0", 1)[0].decode("ascii", "replace")
                            detail += f" name={name}"
                        detail += f" D0={registers[0]:08x} D1={registers[1]:08x} A0={registers[8]:08x} A1={registers[9]:08x}"
                        record("parent vector", pc, detail)
                parent_put = parent is not None and pc in (parent + 0xA58, parent + 0xACA)
                child_put = party_entry is not None and pc == party_entry + 0xD6
                parent_reply = parent is not None and pc == parent + 0xAB0
                child_reply = party_entry is not None and pc == party_entry + 0x106
                if ((parent_put or child_put) and instruction == bytes.fromhex("4eaefe92")) or (
                    (parent_reply or child_reply) and instruction == bytes.fromhex("4eaefe86")
                ):
                    message = read(registers[9], 40)
                    if len(message) == 40:
                        event = "PutMsg" if parent_put or child_put else "ReplyMsg"
                        sender = "parent" if parent_put or parent_reply else "bcdfp"
                        record(f"{sender} {event}", pc,
                               f"A0={registers[8]:06x} message={registers[9]:06x} "
                               f"length={int.from_bytes(message[18:20], 'big')} "
                               f"field14={int.from_bytes(message[20:22], 'big'):04x}")
                        name = f"message-{frame_number()}-{pc:06x}.bin"
                        (out / name).write_bytes(message)
                if parent is not None and pc == parent + 0xA1C and instruction == bytes.fromhex("4eaeff76"):
                    name = read(registers[1], 48).split(b"\0", 1)[0].decode("ascii", "replace")
                    record("CreateProc", pc,
                           f"name={name!r} segment={registers[3] * 4:06x} stack={registers[4]}")
                if party_entry is not None and pc == party_entry + 0x21A6 and instruction == bytes.fromhex("4eaeffd6"):
                    address, size = registers[2], registers[3]
                    party_read_address = address if size == 63010 else None
                    record("bcdfp DOS Read", pc, f"destination={address:06x} bytes={size}")
                if (party_entry is not None and pc == party_entry + 0x21B2
                        and instruction == bytes.fromhex("4eaeffdc") and party_read_address is not None):
                    address, size = party_read_address, registers[0]
                    party_read_address = None
                    record("bcdfp DOS Close", pc, f"destination={address:06x} read_result={size}")
                    if size == 63010:
                        first = min(size, 0x10000 - (address & 0xFFFF))
                        payload = read(address, first)
                        if first < size:
                            payload += read(address + first, size - first)
                        if len(payload) == size:
                            (out / "bcdfp-bcdfo.bin").write_bytes(payload)
                if instruction in (bytes.fromhex("4eaeff6a"), bytes.fromhex("4eaeffe2")):
                    name = read(registers[1], 64).split(b"\0", 1)[0].lower()
                    if instruction == bytes.fromhex("4eaeff6a") and name in (b"blackcrypt", b"bcdfq", b"bcdfp", b"bcdft"):
                        if frame_number() <= 1450:
                            loads.add(name)
                        record("LoadSeg", pc, name.decode())
                    if instruction == bytes.fromhex("4eaeffe2") and name == b"bcdfr":
                        record("Open", pc, name.decode())
            elif opcode == 0x2C5F and parent is not None and pc == parent + 0x29B0:
                process = registers[0]
                block = read(process, 256)
                if len(block) == 256:
                    cli = int.from_bytes(block[172:176], "big") * 4
                    cli_block = read(cli, 64) if cli else b""
                    name = int.from_bytes(cli_block[16:20], "big") * 4
                    command = read(name, 32) if name else b""
                    guest_name = command[1:1 + command[0]].decode("ascii", "replace") if command else ""
                    record("FindTask return", pc, f"process={process:06x} CLI={cli:06x} name={guest_name!r}")
                    (out / "blackcrypt-process.bin").write_bytes(block)
                    (out / "blackcrypt-cli.bin").write_bytes(cli_block)
            elif opcode == 0x2C5F and party_entry is not None and pc == party_entry + 0x4300:
                process = registers[0]
                block = read(process, 256)
                if len(block) == 256:
                    cli = int.from_bytes(block[172:176], "big") * 4
                    record("bcdfp FindTask return", pc, f"process={process:06x} port={process + 92:06x} CLI={cli:06x}")
                    (out / "bcdfp-process.bin").write_bytes(block)
            elif opcode == 0x4E91 and parent is not None and pc == parent + 0xB2C:
                entry = registers[9]
                code = read(entry, 5284)
                if code.startswith(bytes.fromhex("4bfa01aa2b480026700043fa0193")):
                    overlay_entered = True
                    (out / "bcdfq-code.bin").write_bytes(code)
                    (out / "bcdfq-entry-a0.bin").write_bytes(read(registers[8], 96))
                    next_link = int.from_bytes(read(entry - 4, 4), "big")
                    data = next_link * 4 + 4
                    (out / "bcdfq-data.bin").write_bytes(read(data, 81700))
                    record("bcdfq call", pc,
                           f"entry={entry:06x} data={data:06x} A0={registers[8]:06x}")
            return original(value)
        return dispatch

    for table in tables:
        for opcode in (0x4EFA, 0x4EAE, 0x4E91, 0x2C5F):
            original = table[opcode]
            if original:
                callback = wrap(handler(original), opcode)
                callbacks.append((table, opcode, original, callback))
                table[opcode] = C.cast(callback, C.c_void_p).value

    def restore():
        for table, opcode, original, _ in callbacks:
            table[opcode] = original

    def verify():
        if parent is None or not overlay_entered or not {b"blackcrypt", b"bcdfq"} <= loads:
            raise SystemExit("Expected BlackCrypt and bcdfq launch events were not captured")
        print(f"bcdft LoadSeg observed through title: {b'bcdft' in loads}")

    return restore, verify


def checkpoint_io(core, state_in, state_out):
    core.retro_serialize_size.restype = C.c_size_t
    for name in ("retro_serialize", "retro_unserialize"):
        function = getattr(core, name)
        function.argtypes = [C.c_void_p, C.c_size_t]
        function.restype = C.c_bool
    if state_in:
        data = state_in.read_bytes()
        if not data or not core.retro_unserialize(data, len(data)):
            raise SystemExit("PUAE rejected the checkpoint")
    if state_out:
        size = core.retro_serialize_size()
        if not size:
            raise SystemExit("PUAE reported no serializable state")
        data = C.create_string_buffer(size)
        if not core.retro_serialize(data, size):
            raise SystemExit("PUAE failed to serialize the checkpoint")
        state_out.write_bytes(data.raw)
        print(f"saved {state_out} ({size} bytes)")


def dump_session_memory(core, out, regions):
    core.memory_get_real_address.restype = C.c_void_p
    registers = (C.c_uint32 * 21).in_dll(core, "regs")
    pc = (registers[16] + registers[18] - registers[20]) & 0xFFFFFFFF
    state = {"pc": f"{pc:06x}", "d": list(registers[:8]), "a": list(registers[8:16])}
    (out / "session-registers.json").write_text(json.dumps(state, indent=2) + "\n")
    for address, length in regions:
        chunks = []
        end = address + length
        start = address
        while start < end:
            # Reads never cross a 64 KiB bank, which may have a separate host backing.
            size = min(end - start, 0x10000 - (start & 0xFFFF))
            if not core.memory_valid_address(start, size):
                raise SystemExit(f"Guest memory {start:06x}+{size:x} is not backed by readable memory")
            pointer = core.memory_get_real_address(start)
            chunks.append(C.string_at(pointer, size))
            start += size
        (out / f"memory-{address:06x}-{length:x}.bin").write_bytes(b"".join(chunks))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("mode", choices=("title", "bootstrap", "launch", "session"))
    parser.add_argument("content", type=Path)
    parser.add_argument("--core", type=Path, default=Path.home() /
                        "Library/Application Support/RetroArch/cores/puae_libretro.dylib")
    parser.add_argument("--out", type=Path, default=Path("inputs/reference"))
    parser.add_argument("--frames", type=int, help="frames to run in session or launch mode")
    parser.add_argument("--load-state", type=Path)
    parser.add_argument("--save-state", type=Path)
    parser.add_argument("--inputs", type=Path, help="JSON rows [first frame, end frame, device, key, value]")
    parser.add_argument("--memory", action="append", default=[], metavar="BASE:LENGTH")
    args = parser.parse_args()
    if args.frames is not None and args.frames < 1:
        parser.error("--frames must be positive")
    if (args.load_state or args.save_state or args.memory) and args.mode != "session":
        parser.error("checkpoint and memory arguments require session mode")
    if (args.frames is not None or args.inputs) and args.mode not in ("session", "launch"):
        parser.error("frame and input arguments require session or launch mode")
    if args.mode == "launch" and args.frames is not None and args.frames < 1451:
        parser.error("launch mode requires at least 1451 frames")
    try:
        regions = [tuple(int(value, 0) for value in region.split(":")) for region in args.memory]
        if any(base < 0 or length <= 0 or base + length > 0x1000000 for base, length in regions):
            raise ValueError
        input_rows = json.loads(args.inputs.read_text()) if args.inputs else []
        if any(len(row) != 5 or any(not isinstance(value, int) for value in row)
               for row in input_rows):
            raise ValueError
    except (ValueError, TypeError):
        parser.error("Invalid memory range or input rows")
    out = args.out.resolve()
    system_dir, save_dir = out / "system", out / "save"
    if not args.content.is_file() or not system_dir.is_dir() or not save_dir.is_dir():
        parser.error("Provide the content file and prepare the system/ and save/ directories in --out")
    fingerprint = None
    if args.mode != "title":
        with args.core.open("rb") as core_file:
            digest = hashlib.file_digest(core_file, "sha256").hexdigest()
        if digest != PUAE_CAPTURE_SHA256:
            parser.error("Tracing requires the recorded PUAE build because it uses internal symbols")
        if args.mode == "session":
            with args.content.open("rb") as content_file:
                fingerprint = {"core_sha256": digest,
                               "content_sha256": hashlib.file_digest(content_file, "sha256").hexdigest()}
    if args.load_state:
        manifest = args.load_state.with_suffix(args.load_state.suffix + ".json")
        if manifest.is_file():
            previous = json.loads(manifest.read_text())
            if any(previous.get(key) != value for key, value in fingerprint.items()):
                parser.error("The checkpoint was captured with a different core or archive")

    core = C.CDLL(str(args.core))
    callbacks = []

    def setter(name, result, *types):
        def install(function):
            callback = C.CFUNCTYPE(result, *types)(function)
            callbacks.append(callback)
            getattr(core, "retro_set_" + name)(callback)
            return function
        return install

    directories = {SYSTEM_DIRECTORY: bytes(system_dir), GET_SAVE_DIRECTORY: bytes(save_dir)}
    options = {b"puae_use_whdload": b"files", b"puae_use_whdload_buttonwait": b"disabled"}
    pixel_format = 0
    frame = 0
    title_written = False
    session_frame = None

    # PUAE expects a logger. Its variadic arguments cannot be read by ctypes callbacks.
    @C.CFUNCTYPE(None, C.c_int, C.c_char_p)
    def log(_level, _format):
        pass

    @setter("environment", C.c_bool, C.c_uint, C.c_void_p)
    def environment(command, data):
        nonlocal pixel_format
        if command in directories:
            C.c_char_p.from_address(data).value = directories[command]
            return True
        if command == SET_PIXEL_FORMAT:
            pixel_format = C.c_int.from_address(data).value
            return pixel_format in (0, 1, 2)
        if command == GET_VARIABLE:
            variable = Variable.from_address(data)
            variable.value = options.get(variable.key)
            return variable.value is not None
        if command == SET_VARIABLES:
            variables = C.cast(data, C.POINTER(Variable))
            index = 0
            while variables[index].key:
                name, values = variables[index].value.split(b"; ", 1)
                options.setdefault(variables[index].key, values.split(b"|", 1)[0])
                index += 1
            return True
        if command == GET_VARIABLE_UPDATE:
            C.c_bool.from_address(data).value = False
            return True
        if command == GET_LOG_INTERFACE:
            C.c_void_p.from_address(data).value = C.cast(log, C.c_void_p).value
            return True
        return False

    @setter("video_refresh", None, C.c_void_p, C.c_uint, C.c_uint, C.c_size_t)
    def video(data, width, height, pitch):
        nonlocal title_written, session_frame
        if args.mode == "session" and data:
            session_frame = (C.string_at(data, pitch * height), width, height, pitch, pixel_format)
        elif args.mode != "bootstrap" and data and frame in (400, 1450):
            name = "raven" if frame == 400 else "title"
            save_png(out / f"original-{name}.png", data, width, height, pitch, pixel_format)
            print(f"frame={frame} {width}x{height} original-{name}.png")
            title_written = frame == 1450

    setter("audio_sample", None, C.c_int16, C.c_int16)(lambda left, right: None)
    setter("audio_sample_batch", C.c_size_t, C.c_void_p, C.c_size_t)(lambda data, count: count)
    setter("input_poll", None)(lambda: None)
    @setter("input_state", C.c_int16, C.c_uint, C.c_uint, C.c_uint, C.c_uint)
    def input_state(_port, device, _index, key):
        for start, end, recorded_device, recorded_key, value in input_rows:
            if start <= frame < end and device == recorded_device and key == recorded_key:
                return value
        return 0

    print(f"PUAE mode={args.mode} content={args.content.resolve()}")
    core.retro_init()
    core.retro_load_game.argtypes = [C.POINTER(Game)]
    core.retro_load_game.restype = C.c_bool
    if not core.retro_load_game(C.byref(Game(bytes(args.content.resolve()), None, 0, None))):
        core.retro_deinit()
        raise SystemExit("PUAE failed to load content")
    captures = []
    restore = lambda: None
    verify = lambda: None
    try:
        if args.mode == "session" and args.load_state:
            core.retro_run()
            checkpoint_io(core, args.load_state, None)
        frames = args.frames or {"session": 1, "bootstrap": 1800, "title": 1451, "launch": 1451}[args.mode]
        for frame in range(frames):
            core.retro_run()
            if args.mode == "bootstrap" and frame == 0:
                captures, restore = install_capture(core, out, lambda: frame)
            if args.mode == "launch" and frame == 0:
                restore, verify = install_launch_trace(core, out, lambda: frame)
            if captures:
                break
        if args.mode == "session":
            dump_session_memory(core, out, regions)
            if args.save_state:
                checkpoint_io(core, None, args.save_state)
                state_manifest = args.save_state.with_suffix(args.save_state.suffix + ".json")
                state_manifest.write_text(json.dumps({**fingerprint, "frames_run": frames}, indent=2) + "\n")
            if session_frame:
                save_png(out / "session.png", *session_frame)
    finally:
        restore()
        core.retro_unload_game()
        core.retro_deinit()
    if args.mode == "bootstrap" and captures != [RELOCATED_HUNKS[0][0]]:
        raise SystemExit("Bootstrap handoff was not captured")
    if args.mode in ("launch", "title") and not title_written:
        raise SystemExit("PUAE did not emit pixels at the expected title frame")
    verify()


if __name__ == "__main__":
    main()

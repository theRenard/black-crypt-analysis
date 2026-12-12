package local.blackcrypt.intro;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.net.Uri;
import android.os.Bundle;
import android.view.Gravity;
import android.widget.Button;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import java.io.File;
import java.io.IOException;
import java.io.InputStream;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.security.MessageDigest;
import java.security.NoSuchAlgorithmException;
import java.util.Arrays;

public final class IntroActivity extends Activity {
    private static final int PICK_FILES = 1;
    private static final int WIDTH = 320;
    private static final int HEIGHT = 200;
    private static final byte[] PPM_HEADER = "P6\n320 200\n255\n".getBytes(StandardCharsets.US_ASCII);
    private static final String CODE_SHA256 =
        "363ff52b079896733d4f3dd7e26c4fc412d9ca082bcafc6adedc2243ac921587";
    private static final String RESOURCES_SHA256 =
        "8ea040fb79991a0fc21f5627b1e055dc9ffd4bbd522955f9a453486fc4ace0f0";

    static {
        System.loadLibrary("intro");
    }

    private static native int render(String code, String resources, String title);

    @Override
    public void onCreate(Bundle state) {
        super.onCreate(state);
        File code = new File(getFilesDir(), "bcdfq");
        File resources = new File(getFilesDir(), "bcdfr");
        if (code.isFile() && resources.isFile()) {
            showTitle(code, resources);
        } else {
            showPicker("Select bcdfq and bcdfr from your extracted Black Crypt archive.");
        }
    }

    private void showPicker(String message) {
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        TextView instructions = new TextView(this);
        instructions.setText(message);
        instructions.setGravity(Gravity.CENTER);
        layout.addView(instructions);
        Button pick = new Button(this);
        pick.setText("Select game files");
        pick.setOnClickListener(v -> {
            Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            intent.addCategory(Intent.CATEGORY_OPENABLE);
            intent.setType("*/*");
            intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(intent, PICK_FILES);
        });
        layout.addView(pick);
        setContentView(layout);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        super.onActivityResult(request, result, data);
        if (request != PICK_FILES || result != RESULT_OK || data == null)
            return;
        if (data.getClipData() == null || data.getClipData().getItemCount() != 2) {
            showPicker("Select both bcdfq and bcdfr.");
            return;
        }
        try {
            byte[] code = null;
            byte[] resources = null;
            for (int i = 0; i < 2; ++i) {
                Uri uri = data.getClipData().getItemAt(i).getUri();
                byte[] bytes = readGameFile(uri);
                String hash = sha256(bytes);
                if (CODE_SHA256.equals(hash))
                    code = bytes;
                if (RESOURCES_SHA256.equals(hash))
                    resources = bytes;
            }
            if (code == null || resources == null) {
                showPicker("These files differ from the supported Black Crypt WHDLoad version.");
                return;
            }
            File codeFile = new File(getFilesDir(), "bcdfq");
            File resourcesFile = new File(getFilesDir(), "bcdfr");
            Files.write(codeFile.toPath(), code);
            Files.write(resourcesFile.toPath(), resources);
            showTitle(codeFile, resourcesFile);
        } catch (IOException | NoSuchAlgorithmException exception) {
            showPicker("Could not import the selected files.");
        }
    }

    private byte[] readGameFile(Uri uri) throws IOException {
        final int maxSize = 138560;
        try (InputStream stream = getContentResolver().openInputStream(uri)) {
            if (stream == null)
                throw new IOException("Missing input stream");
            byte[] buffer = new byte[maxSize];
            int length = 0;
            while (length < maxSize) {
                int count = stream.read(buffer, length, maxSize - length);
                if (count < 0)
                    return Arrays.copyOf(buffer, length);
                length += count;
            }
            if (stream.read() != -1)
                throw new IOException("Unexpected file size");
            return buffer;
        }
    }

    private static String sha256(byte[] input) throws NoSuchAlgorithmException {
        StringBuilder result = new StringBuilder(64);
        for (byte value : MessageDigest.getInstance("SHA-256").digest(input)) {
            result.append(Character.forDigit((value & 255) >>> 4, 16));
            result.append(Character.forDigit(value & 15, 16));
        }
        return result.toString();
    }

    private void showTitle(File code, File resources) {
        try {
            File title = new File(getCacheDir(), "title.ppm");
            if (render(code.getPath(), resources.getPath(), title.getPath()) != 0)
                throw new IOException("Native intro failed");
            byte[] bytes = Files.readAllBytes(title.toPath());
            if (bytes.length != PPM_HEADER.length + WIDTH * HEIGHT * 3)
                throw new IOException("Invalid title frame");
            int[] pixels = new int[WIDTH * HEIGHT];
            int start = PPM_HEADER.length;
            for (int i = 0; i < pixels.length; ++i) {
                int offset = start + i * 3;
                pixels[i] = 0xff000000 | (bytes[offset] & 255) << 16 |
                    (bytes[offset + 1] & 255) << 8 | (bytes[offset + 2] & 255);
            }
            ImageView image = new ImageView(this);
            image.setContentDescription("Black Crypt title");
            image.setScaleType(ImageView.ScaleType.FIT_CENTER);
            image.setBackgroundColor(0xff000000);
            image.setImageBitmap(Bitmap.createBitmap(pixels, WIDTH, HEIGHT, Bitmap.Config.ARGB_8888));
            setContentView(image);
        } catch (IOException exception) {
            showPicker("Could not render the title. Select the game files again.");
        }
    }
}

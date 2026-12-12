/* Included after the translated runtime to render its planar guest bitmap. */
static int emit_intro_frame(const char *path, uint32_t bitmap, const uint16_t *palette) {
    const unsigned row_bytes = 40, height = 200, planes = 6;
    if (bitmap > sizeof MEM - row_bytes * height * planes)
        return 0;
    FILE *file = fopen(path, "wb");
    if (!file)
        return 0;
    fprintf(file, "P6\n320 200\n255\n");
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < row_bytes * 8; ++x) {
            unsigned index = 0;
            for (unsigned plane = 0; plane < planes; ++plane) {
                unsigned byte = MEM[bitmap + (plane * height + y) * row_bytes + x / 8];
                index |= ((byte >> (7 - x % 8)) & 1u) << plane;
            }
            unsigned color = palette[index & 31];
            unsigned dim = index >= 32 ? 2 : 1;
            fputc(((color >> 8) & 15) * 17 / dim, file);
            fputc(((color >> 4) & 15) * 17 / dim, file);
            fputc((color & 15) * 17 / dim, file);
        }
    }
    const int failed = ferror(file);
    return fclose(file) == 0 && !failed;
}


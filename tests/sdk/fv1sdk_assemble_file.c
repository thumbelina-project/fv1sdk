#include <fv1/sdk.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char* read_file(const char* path, size_t* size_out) {
    FILE* f = fopen(path, "rb");
    long length;
    unsigned char* data;

    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    length = ftell(f);
    if (length < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }

    data = (unsigned char*)malloc((size_t)length + 1u);
    if (!data) {
        fclose(f);
        return NULL;
    }

    if (length > 0 &&
        fread(data, 1, (size_t)length, f) != (size_t)length) {
        free(data);
        fclose(f);
        return NULL;
    }

    data[(size_t)length] = 0;
    fclose(f);
    *size_out = (size_t)length;
    return data;
}

int main(int argc, char** argv) {
    size_t source_size = 0;
    unsigned char* source;
    unsigned char image[FV1_SDK_PROGRAM_BYTES];
    char diagnostic[4096];
    fv1_sdk_compile_report_v1 report;
    fv1_sdk_result result;
    FILE* out;

    if (argc != 3) {
        fprintf(stderr, "usage: %s <input.spn> <output.bin>\n", argv[0]);
        return 2;
    }

    source = read_file(argv[1], &source_size);
    if (!source) {
        fprintf(stderr, "cannot read %s\n", argv[1]);
        return 3;
    }

    fv1_sdk_compile_report_v1_init(&report);
    result = fv1_sdk_compile_spinasm_v1(
        (const char*)source,
        source_size,
        image,
        sizeof(image),
        &report,
        diagnostic,
        sizeof(diagnostic));
    free(source);

    if (result != FV1_SDK_OK) {
        fprintf(stderr, "compile failed at line %u: %s\n",
                report.error_line,
                diagnostic[0] ? diagnostic : fv1_sdk_result_string(result));
        return 4;
    }

    out = fopen(argv[2], "wb");
    if (!out) {
        fprintf(stderr, "cannot create %s\n", argv[2]);
        return 5;
    }
    if (fwrite(image, 1, sizeof(image), out) != sizeof(image)) {
        fclose(out);
        return 6;
    }
    fclose(out);
    return 0;
}

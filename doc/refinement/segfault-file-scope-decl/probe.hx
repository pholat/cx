#include <stdint.h>

typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef int int32_t;

struct Blob {
    uint8_t *data;
    size_t len;
};

typedef uint32_t (*blob_fn)(void *ctx, const uint8_t *data, uint32_t len);

struct Holder {
    blob_fn cb;
    void *ctx;
    uint8_t flag;
};

int add(int a, int b);
void take_blob(const Blob *b);

#include <aibc/aibc.h>

int main(void) {
    aibc_v1_version version = {0};
    aibc_v1_runtime* runtime = NULL;
    version.struct_size = (uint32_t)sizeof(version);
    if (aibc_v1_get_version(&version) != AIBC_STATUS_OK || version.major != AIBC_VERSION_MAJOR ||
        version.minor != AIBC_VERSION_MINOR || version.patch != AIBC_VERSION_PATCH ||
        version.abi_version != AIBC_ABI_VERSION) {
        return 1;
    }
    if (aibc_v1_runtime_create(NULL, &runtime) != AIBC_STATUS_OK || runtime == NULL) {
        return 2;
    }
    aibc_v1_runtime_release(runtime);
    return 0;
}

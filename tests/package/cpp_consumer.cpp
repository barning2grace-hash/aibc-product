#include <aibc/aibc.hpp>

int main() {
    aibc::Runtime runtime;
    if (aibc::Runtime::create(runtime) != AIBC_STATUS_OK || runtime.native_handle() == nullptr) {
        return 1;
    }
    return 0;
}

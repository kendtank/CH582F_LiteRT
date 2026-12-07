#if __cplusplus < 201703L
#error "C++17 is required"
#endif

// Inspect this value after startup: the constructor should change it to 17.
extern "C" {
volatile int cpp_constructor_check = 0;
long cpp_language_version(void) { return __cplusplus; }
}

namespace {
struct ConstructorCheck {
    ConstructorCheck() { cpp_constructor_check = 17; }
};
ConstructorCheck constructor_check;
}

int cpp17_check()
{
    if constexpr (sizeof(int) >= 2) {
        return 17;
    } else {
        return 0;
    }
}

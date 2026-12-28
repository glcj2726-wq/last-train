#include <charconv>
#include <string_view>

// Exercise CTest argument passing and C++17 without engine headers or DLLs.
int main(int argc, char** argv) {
    if (argc != 2) {
        return 1;
    }
    const std::string_view input(argv[1]);
    const char* end = input.data() + input.size();
    int value = 0;
    const auto [next, error] = std::from_chars(input.data(), end, value);
    return error == std::errc{} && next == end && value == 17 ? 0 : 1;
}

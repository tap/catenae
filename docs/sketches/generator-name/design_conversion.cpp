// A generator whose design is an int and which is made from an int or a double, neither explicit. Prints "2 2 2 1" with the change and without.
#include <catenae/catenae.h>
#include <cstdio>
struct g_int {
    using output_port = catenae::port<float, 1>;
    using design_type = int;
    struct state {};
    static constexpr bool rests_at_zero = true;
    constexpr g_int(int) noexcept : how(1) {}
    constexpr g_int(double) noexcept : how(2) {}
    constexpr int design() const noexcept { return 0; }
    constexpr void set_design(const int&) noexcept {}
    void generate(state&, catenae::span<float>) const noexcept {}
    int how;
};
template <> struct catenae::is_generator<g_int> : std::true_type {};
int main() {
    std::printf("%d %d %d %d\n", catenae::emit<1, g_int>(5.0).generator().how, catenae::emit<1, g_int>(5.0f).generator().how,
                catenae::emit<1, g_int>{5.0}.generator().how, catenae::emit<1, g_int>(5).generator().how);
}

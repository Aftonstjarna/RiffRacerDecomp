#include "render.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <utility>
#include <vector>

using namespace rr::recovered;
using namespace rr::recovered::render;

namespace {
struct TraceLog {
    int id = 0;
    std::vector<std::pair<int, int>> calls;
    int table = 0;
    int col = 0;
};

void record_release(ShaderBinding* b) {
    auto* log = static_cast<TraceLog*>(b->user_data);
    log->calls.emplace_back(log->table, log->col);
}
} // namespace

int main() {
    // 1. Matrix scaling: uniform, negative, zero, translation preservation.
    {
        Matrix3x4 m{{
            1.0f, 2.0f, 3.0f,
            4.0f, 5.0f, 6.0f,
            7.0f, 8.0f, 9.0f,
            10.0f, -20.0f, 30.0f
        }};
        scale_matrix(m, 2.0f, -0.5f, 0.0f);
        assert(m.values[0] == 2.0f && m.values[1] == 4.0f && m.values[2] == 6.0f);
        assert(m.values[3] == -2.0f && m.values[4] == -2.5f && m.values[5] == -3.0f);
        assert(m.values[6] == 0.0f && m.values[7] == 0.0f && m.values[8] == 0.0f);
        assert(m.values[9] == 10.0f && m.values[10] == -20.0f && m.values[11] == 30.0f);
    }

    // 2. Shader base ctor: zeroes owned slots while preserving unowned fields.
    {
        ShaderBase s;
        s.vtable = 0x12345678u;
        s.unknown_04 = 0xaaaa0004u;
        s.unknown_08 = 0xaaaa0008u;
        for (auto& f : s.fields_0c_through_38) f = 0xdeadbeefu;
        s.unknown_3c = 0xaaaa003cu;
        s.unknown_40 = 0xaaaa0040u;
        s.field_44 = 0xdeadbeefu;
        s.unknown_48 = 0xaaaa0048u;
        s.unknown_4c = 0xaaaa004cu;
        s.field_50 = 0xdeadbeefu;
        s.field_54 = 0xdeadbeefu;

        auto& out = init_shader_base(s);
        assert(&out == &s);
        assert(s.vtable == kWsShaderVtable);
        for (auto f : s.fields_0c_through_38) assert(f == 0);
        assert(s.field_44 == 0 && s.field_50 == 0 && s.field_54 == 0);
        assert(s.unknown_04 == 0xaaaa0004u && s.unknown_08 == 0xaaaa0008u);
        assert(s.unknown_3c == 0xaaaa003cu && s.unknown_40 == 0xaaaa0040u);
        assert(s.unknown_48 == 0xaaaa0048u && s.unknown_4c == 0xaaaa004cu);
    }

    // 3. Binding cleanup: column-major order, no deduplication, no table clearing.
    {
        ShaderBindings bindings;
        TraceLog log_a{1, {}, 0, 0};
        TraceLog log_b{2, {}, 1, 0};
        TraceLog log_c{3, {}, 0, 1};
        std::vector<int> order;
        struct OrderItem {
            int id;
            std::vector<int>* order;
        };
        auto ordered_cb = [](ShaderBinding* b) {
            auto* item = static_cast<OrderItem*>(b->user_data);
            item->order->push_back(item->id);
        };
        OrderItem item_c0_t3{1, &order}, item_c0_t5{2, &order}, item_c1_t0{3, &order};
        ShaderBinding b0{ordered_cb, &item_c0_t3};
        ShaderBinding b1{ordered_cb, &item_c0_t5};
        ShaderBinding b2{ordered_cb, &item_c1_t0};
        ShaderBinding b_noop{record_release, &log_a};
        (void)log_b;
        (void)log_c;

        bindings.tables[3][0] = &b0;
        bindings.tables[5][0] = &b1;
        bindings.tables[0][1] = &b2;
        bindings.tables[2][279] = &b_noop;
        bindings.tables[4][279] = &b_noop; // shared pointer must be invoked twice

        cleanup_shader_bindings(bindings);
        assert((order == std::vector<int>{1, 2, 3}));
        assert(log_a.calls.size() == 2);
        assert(bindings.tables[3][0] == &b0);
        assert(bindings.tables[4][279] == &b_noop);
    }

    std::cout << "PASS: subsystems/render matrix scale, shader base ctor, and binding cleanup\n";
    return 0;
}

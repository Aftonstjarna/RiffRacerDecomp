#include "render.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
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

// ---------------------------------------------------------------------------
// ConstantTable test double (covers both slot 5/6/8 enumeration and slot 9)
// ---------------------------------------------------------------------------

struct MockConstantTable;

struct MockConstantEvent {
    std::string op;
    std::uint32_t index = 0;
    std::uint32_t count = 0;
    const char* name = nullptr;
    ParameterHandle handle = nullptr;
};

struct MockConstantTable {
    ConstantTable base{};
    std::int32_t table_status = 0;
    std::int32_t param_status = 0;
    std::uint32_t count = 0;
    ParameterHandle handles[16]{};
    const char* names[16]{};
    std::vector<MockConstantEvent> events;
    void (*on_query)(MockConstantTable* self, const char* name) = nullptr;
    void* hook_ctx = nullptr;
};

std::int32_t mock_get_description(ConstantTable* t, ConstantTableDescription* out) {
    auto* m = static_cast<MockConstantTable*>(t->user_data);
    m->events.push_back({"describe", 0, 0, nullptr, nullptr});
    out->creator = "mock";
    out->version = 0x300u;
    out->constants = m->count;
    return m->table_status;
}

ParameterHandle mock_get_constant(ConstantTable* t,
                                  ParameterHandle parent,
                                  std::uint32_t index) {
    auto* m = static_cast<MockConstantTable*>(t->user_data);
    m->events.push_back({"constant", index, 0, nullptr, parent});
    assert(parent == nullptr);
    if (index >= m->count || index >= 16u) {
        return nullptr;
    }
    return m->handles[index];
}

std::int32_t mock_get_parameter_description(ConstantTable* t,
                                            ParameterHandle handle,
                                            ParameterDescription* out,
                                            std::uint32_t* count) {
    auto* m = static_cast<MockConstantTable*>(t->user_data);
    assert(count != nullptr);
    assert(*count == 1u);
    std::uint32_t idx = 0;
    while (idx < 16u && m->handles[idx] != handle) {
        ++idx;
    }
    m->events.push_back({"param_desc", idx, *count, nullptr, handle});
    *out = ParameterDescription{};
    out->register_set = 0x6b6b6b6bu;
    out->bytes = 0x6b6b6b6bu;
    out->name = (idx < 16u) ? m->names[idx] : nullptr;
    *count = 0xabcdef01u; // Must be reset to 1 before the next call.
    return m->param_status;
}

ParameterHandle mock_get_constant_by_name(ConstantTable* t,
                                          ParameterHandle parent,
                                          const char* name) {
    auto* m = static_cast<MockConstantTable*>(t->user_data);
    assert(parent == nullptr);
    m->events.push_back({"by_name", 0, 0, name, parent});
    if (m->on_query != nullptr) {
        m->on_query(m, name);
    }
    for (std::uint32_t i = 0; i < m->count && i < 16u; ++i) {
        if (m->names[i] != nullptr && name != nullptr &&
            std::strcmp(m->names[i], name) == 0) {
            return m->handles[i];
        }
    }
    return nullptr;
}

const ConstantTableVtable kMockConstantVtable{
    mock_get_description,
    mock_get_parameter_description,
    mock_get_constant,
    mock_get_constant_by_name,
};

void init_mock_table(MockConstantTable& m) {
    m.base.vtable = &kMockConstantVtable;
    m.base.user_data = &m;
    m.events.clear();
}

// ---------------------------------------------------------------------------
// ComResource / GraphicsDevice test doubles
// ---------------------------------------------------------------------------

struct MockResource {
    ComResource base{};
    int id = 0;
    int release_calls = 0;
    std::vector<int>* release_log = nullptr;
    void (*on_release)(MockResource* self) = nullptr;
    std::int32_t surface_status = 0;
    ComResource* surface_result = nullptr;
    std::vector<std::string>* ops_log = nullptr;
    void* hook_ctx = nullptr;
};

std::uint32_t mock_com_release(ComResource* r) {
    auto* m = static_cast<MockResource*>(r->user_data);
    ++m->release_calls;
    if (m->release_log != nullptr) {
        m->release_log->push_back(m->id);
    }
    if (m->ops_log != nullptr) {
        m->ops_log->push_back("release:" + std::to_string(m->id));
    }
    if (m->on_release != nullptr) {
        m->on_release(m);
    }
    return 0u;
}

std::int32_t mock_get_surface_level(ComResource* r,
                                    std::uint32_t level,
                                    ComResource** out_surface) {
    auto* m = static_cast<MockResource*>(r->user_data);
    assert(level == 0u);
    if (m->ops_log != nullptr) {
        m->ops_log->push_back("get_surface_level:" + std::to_string(m->id));
    }
    if (m->surface_status >= 0) {
        *out_surface = m->surface_result;
    }
    return m->surface_status;
}

const ComResourceVtable kMockComVtable{
    mock_com_release,
    mock_get_surface_level,
};

void init_mock_resource(MockResource& r, int id, std::vector<int>* log = nullptr) {
    r.base.vtable = &kMockComVtable;
    r.base.user_data = &r;
    r.id = id;
    r.release_calls = 0;
    r.release_log = log;
}

struct MockGraphicsDevice {
    GraphicsDevice base{};
    int id = 0;
    std::vector<std::string> ops;
    std::vector<std::pair<int, std::uint32_t>> set_texture_calls;
    std::int32_t create_tex0_hr = 0;
    std::int32_t create_tex1_hr = 0;
    std::int32_t create_depth_hr = 0;
    std::int32_t create_readback_hr = 0;
    std::int32_t set_rt_hr = 0;
    std::int32_t set_depth_hr = 0;
    std::int32_t set_vp_hr = 0;
    std::int32_t set_tex_hr = 0;
    int tex_create_count = 0;
    ComResource* tex0 = nullptr;
    ComResource* tex1 = nullptr;
    ComResource* depth = nullptr;
    ComResource* readback = nullptr;
    ComResource* bound_rt = nullptr;
    ComResource* bound_depth = nullptr;
    DeviceViewport bound_vp{};
    void (*on_step)(MockGraphicsDevice* dev, const char* op, std::uint32_t arg) = nullptr;
    void* hook_ctx = nullptr;
};

std::int32_t mock_create_texture(GraphicsDevice* self,
                                 std::uint32_t width,
                                 std::uint32_t height,
                                 std::uint32_t levels,
                                 std::uint32_t usage,
                                 std::uint32_t format,
                                 std::uint32_t pool,
                                 ComResource** out_texture,
                                 void* shared_handle) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    assert(levels == 1u && usage == 1u && pool == 0u && shared_handle == nullptr);
    const int n = g->tex_create_count++;
    g->ops.push_back("create_texture:" + std::to_string(n) + ":" +
                     std::to_string(width) + "x" + std::to_string(height) +
                     ":fmt=" + std::to_string(format));
    if (g->on_step != nullptr) {
        g->on_step(g, "create_texture", static_cast<std::uint32_t>(n));
    }
    const std::int32_t hr = (n == 0) ? g->create_tex0_hr : g->create_tex1_hr;
    if (hr >= 0) {
        *out_texture = (n == 0) ? g->tex0 : g->tex1;
    }
    return hr;
}

std::int32_t mock_create_depth(GraphicsDevice* self,
                               std::uint32_t width,
                               std::uint32_t height,
                               std::uint32_t format,
                               std::uint32_t multisample,
                               std::uint32_t multisample_quality,
                               std::uint32_t discard,
                               ComResource** out_surface,
                               void* shared_handle) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    assert(multisample == 0u && multisample_quality == 0u && discard == 1u &&
           shared_handle == nullptr);
    g->ops.push_back("create_depth:" + std::to_string(width) + "x" +
                     std::to_string(height) + ":fmt=" + std::to_string(format));
    if (g->create_depth_hr >= 0) {
        *out_surface = g->depth;
    }
    return g->create_depth_hr;
}

std::int32_t mock_create_readback(GraphicsDevice* self,
                                  std::uint32_t width,
                                  std::uint32_t height,
                                  std::uint32_t format,
                                  std::uint32_t pool,
                                  ComResource** out_surface,
                                  void* shared_handle) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    assert(pool == 2u && shared_handle == nullptr);
    g->ops.push_back("create_readback:" + std::to_string(width) + "x" +
                     std::to_string(height) + ":fmt=" + std::to_string(format));
    if (g->create_readback_hr >= 0) {
        *out_surface = g->readback;
    }
    return g->create_readback_hr;
}

std::int32_t mock_set_rt(GraphicsDevice* self, std::uint32_t index, ComResource* target) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    assert(index == 0u);
    g->ops.push_back("set_rt");
    g->bound_rt = target;
    return g->set_rt_hr;
}

std::int32_t mock_set_depth(GraphicsDevice* self, ComResource* depth_surface) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    g->ops.push_back("set_depth");
    g->bound_depth = depth_surface;
    return g->set_depth_hr;
}

std::int32_t mock_set_vp(GraphicsDevice* self, const DeviceViewport* viewport) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    g->ops.push_back("set_vp");
    if (viewport != nullptr) {
        g->bound_vp = *viewport;
    }
    return g->set_vp_hr;
}

std::int32_t mock_set_tex(GraphicsDevice* self,
                          std::uint32_t stage,
                          ComResource* texture) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    assert(texture == nullptr);
    g->set_texture_calls.emplace_back(g->id, stage);
    g->ops.push_back("set_tex:" + std::to_string(stage));
    if (g->on_step != nullptr) {
        g->on_step(g, "set_tex", stage);
    }
    return g->set_tex_hr;
}

const GraphicsDeviceVtable kMockGraphicsVtable{
    mock_create_texture,
    mock_create_depth,
    mock_create_readback,
    mock_set_rt,
    mock_set_depth,
    mock_set_vp,
    mock_set_tex,
};

void init_mock_graphics(MockGraphicsDevice& g, int id) {
    g.base.vtable = &kMockGraphicsVtable;
    g.base.user_data = &g;
    g.id = id;
    g.ops.clear();
    g.set_texture_calls.clear();
    g.tex_create_count = 0;
}

void assert_identity_4x4(const float (&m)[16]) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            assert(m[r * 4 + c] == (r == c ? 1.0f : 0.0f));
        }
    }
}

std::uint32_t xorshift32(std::uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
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

    // 4. Shader base destructor: restores kWsShaderVtable without touching any other fields.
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

        destroy_shader_base(s);
        assert(s.vtable == kWsShaderVtable);
        assert(s.unknown_04 == 0xaaaa0004u && s.unknown_08 == 0xaaaa0008u);
        for (auto f : s.fields_0c_through_38) assert(f == 0xdeadbeefu);
        assert(s.unknown_3c == 0xaaaa003cu && s.unknown_40 == 0xaaaa0040u);
        assert(s.field_44 == 0xdeadbeefu);
        assert(s.unknown_48 == 0xaaaa0048u && s.unknown_4c == 0xaaaa004cu);
        assert(s.field_50 == 0xdeadbeefu && s.field_54 == 0xdeadbeefu);
    }

    // 5. Shader boolean callback: normalizes nonzero bytes to 1 and preserves surrounding bytes.
    {
        ShaderBooleanState state{};
        for (std::size_t i = 0; i < sizeof(state.reserved_00); ++i) {
            state.reserved_00[i] = static_cast<std::uint8_t>(0xa0u + i);
        }
        state.enabled = 0x7fu;

        const std::uint8_t zero_val = 0u;
        apply_shader_boolean_callback(state, &zero_val);
        assert(state.enabled == 0u);

        const std::uint8_t high_val = 0x82u;
        apply_shader_boolean_callback(state, &high_val);
        assert(state.enabled == 1u);

        const std::uint8_t one_val = 1u;
        apply_shader_boolean_callback(state, &one_val);
        assert(state.enabled == 1u);

        for (std::size_t i = 0; i < sizeof(state.reserved_00); ++i) {
            assert(state.reserved_00[i] == static_cast<std::uint8_t>(0xa0u + i));
        }
    }

    // 6. Device indexed handle select: branches on byte +0x03 and indexes +0x04 or +0x420 by +0x44c.
    {
        DeviceHandleTable table{};
        for (std::uint32_t i = 0; i < DeviceHandleTable::kPrimaryHandleCount; ++i) {
            table.primary_handles[i] = 0x1000u + i;
        }
        for (std::uint32_t i = 0; i < DeviceHandleTable::kAlternateHandleCount; ++i) {
            table.alternate_handles[i] = 0x2000u + i;
        }

        table.use_primary = 0u;
        table.active_index = 0u;
        assert(select_device_indexed_handle(table) == 0x2000u);

        table.active_index = 10u;
        assert(select_device_indexed_handle(table) == 0x200au);

        table.use_primary = 1u;
        assert(select_device_indexed_handle(table) == 0x100au);

        table.use_primary = 0xffu;
        table.active_index = 262u;
        assert(select_device_indexed_handle(table) == 0x1106u);
    }

    // 7. source-56: lookup_shader_parameter
    {
        assert(lookup_shader_parameter(nullptr, "a") == nullptr);
        assert(lookup_shader_parameter(nullptr, nullptr) == nullptr);

        static const char kHandleTokens[8] = {1, 2, 3, 4, 5, 6, 7, 8};
        const char* names[8] = {"", "a", "ab", "abc", "abcd", "ABC", "\x80z", "abc"};
        MockConstantTable t{};
        init_mock_table(t);
        t.count = 8;
        for (int i = 0; i < 8; ++i) {
            t.handles[i] = &kHandleTokens[i];
            t.names[i] = names[i];
        }

        // Exact zero required from get_description (both +1 and -1 stop before get_constant).
        t.table_status = 1;
        assert(lookup_shader_parameter(&t.base, "abc") == nullptr);
        assert(t.events.size() == 1 && t.events[0].op == "describe");

        t.events.clear();
        t.table_status = -1;
        assert(lookup_shader_parameter(&t.base, nullptr) == nullptr);
        assert(t.events.size() == 1 && t.events[0].op == "describe");

        // Zero constants.
        t.events.clear();
        t.table_status = 0;
        t.count = 0;
        assert(lookup_shader_parameter(&t.base, "") == nullptr);
        assert(t.events.size() == 1);

        // Full 8-entry search, duplicates, case sensitivity, prefix mismatch, high bit.
        t.count = 8;
        t.param_status = -1; // Ignored status: name must still be compared!
        assert(lookup_shader_parameter(&t.base, "") == &kHandleTokens[0]);
        assert(lookup_shader_parameter(&t.base, "a") == &kHandleTokens[1]);
        assert(lookup_shader_parameter(&t.base, "ab") == &kHandleTokens[2]);
        assert(lookup_shader_parameter(&t.base, "abc") == &kHandleTokens[3]); // first duplicate wins
        assert(lookup_shader_parameter(&t.base, "abcd") == &kHandleTokens[4]);
        assert(lookup_shader_parameter(&t.base, "ABC") == &kHandleTokens[5]);
        assert(lookup_shader_parameter(&t.base, "\x80z") == &kHandleTokens[6]);
        assert(lookup_shader_parameter(&t.base, "AB") == nullptr);
        assert(lookup_shader_parameter(&t.base, "abcde") == nullptr);
        assert(lookup_shader_parameter(&t.base, "missing") == nullptr);

        // Null handle at index 3 falls through to duplicate at index 7 without calling param_desc on index 3.
        t.events.clear();
        t.handles[3] = nullptr;
        assert(lookup_shader_parameter(&t.base, "abc") == &kHandleTokens[7]);
        bool saw_param_desc_for_3 = false;
        for (const auto& ev : t.events) {
            if (ev.op == "param_desc" && ev.index == 3u) {
                saw_param_desc_for_3 = true;
            }
        }
        assert(!saw_param_desc_for_3);

        // Null query with all null handles enumerates all and returns nullptr.
        for (int i = 0; i < 8; ++i) t.handles[i] = nullptr;
        t.events.clear();
        assert(lookup_shader_parameter(&t.base, nullptr) == nullptr);
        assert(t.events.size() == 9); // 1 describe + 8 get_constant
    }

    // 8. source-60: release_shader_manager (cleanup order, callback array reload, load-before-clear)
    {
        auto manager = std::make_unique<ShaderManager>();
        manager->unknown_header[0] = 0x11223344u;
        manager->unknown_header[1] = 0x55667788u;

        std::vector<std::string> seq;
        struct Ctx {
            ShaderManager* mgr;
            ShaderCallback* arr_b[ShaderManager::kCallbackCount];
            MockResource* replacement_vs;
            MockResource* replacement_ps;
            std::vector<std::string>* seq;
        };

        std::vector<int> release_ids;
        MockResource vc0, vs0, pc0, ps0, vs_mut, ps_mut;
        init_mock_resource(vc0, 10, &release_ids);
        init_mock_resource(vs0, 11, &release_ids);
        init_mock_resource(pc0, 12, &release_ids);
        init_mock_resource(ps0, 13, &release_ids);
        init_mock_resource(vs_mut, 91, &release_ids);
        init_mock_resource(ps_mut, 92, &release_ids);

        Ctx ctx{manager.get(), {}, &vs_mut, &ps_mut, &seq};
        vc0.hook_ctx = &ctx;
        pc0.hook_ctx = &ctx;
        vc0.on_release = [](MockResource* self) {
            auto* c = static_cast<Ctx*>(self->hook_ctx);
            c->seq->push_back("rel_vc0");
            // Loaded BEFORE vc0 field is cleared, so vs_mut must be released!
            c->mgr->shaders[0].vertex_shader = &c->replacement_vs->base;
        };
        pc0.on_release = [](MockResource* self) {
            auto* c = static_cast<Ctx*>(self->hook_ctx);
            c->seq->push_back("rel_pc0");
            c->mgr->shaders[0].pixel_shader = &c->replacement_ps->base;
        };
        vs_mut.hook_ctx = &ctx;
        ps_mut.hook_ctx = &ctx;
        vs_mut.on_release = [](MockResource* self) {
            static_cast<Ctx*>(self->hook_ctx)->seq->push_back("rel_vs_mut");
        };
        ps_mut.on_release = [](MockResource* self) {
            static_cast<Ctx*>(self->hook_ctx)->seq->push_back("rel_ps_mut");
        };

        ShaderBinding b0;
        b0.user_data = &seq;
        b0.release = [](ShaderBinding* b) {
            static_cast<std::vector<std::string>*>(b->user_data)->push_back("binding");
        };
        manager->bindings.tables[2][5] = &b0;

        ShaderCallback* arr_a[ShaderManager::kCallbackCount]{};
        struct TestCb {
            ShaderCallback base;
            Ctx* ctx;
            std::string tag;
        };
        TestCb cb0{{[](ShaderCallback* self, std::uint32_t flags) {
            assert(flags == 1u);
            auto* tc = reinterpret_cast<TestCb*>(self->user_data);
            tc->ctx->seq->push_back(tc->tag);
            // Replace manager.callbacks with arr_b mid-loop to verify reload!
            tc->ctx->mgr->callbacks = tc->ctx->arr_b;
        }, nullptr}, &ctx, "cb0"};
        cb0.base.user_data = &cb0;
        TestCb cb_last{{[](ShaderCallback* self, std::uint32_t flags) {
            assert(flags == 1u);
            auto* tc = reinterpret_cast<TestCb*>(self->user_data);
            tc->ctx->seq->push_back(tc->tag);
        }, nullptr}, &ctx, "cb279"};
        cb_last.base.user_data = &cb_last;

        arr_a[0] = &cb0.base;
        ctx.arr_b[279] = &cb_last.base;
        ctx.arr_b[0] = &cb_last.base; // Slot 0 in arr_b must get nulled after cb0 returns!
        manager->callbacks = arr_a;

        manager->shaders[0] = {&vs0.base, &vc0.base, &ps0.base, &pc0.base};

        release_shader_manager(*manager);
        assert((seq == std::vector<std::string>{
            "binding", "cb0", "cb279", "rel_vc0", "rel_vs_mut", "rel_pc0", "rel_ps_mut"
        }));
        assert(manager->callbacks == ctx.arr_b);
        assert(arr_a[0] == &cb0.base);      // arr_a[0] untouched because callbacks swapped
        assert(ctx.arr_b[0] == nullptr);    // arr_b[0] cleared via reloaded pointer
        assert(ctx.arr_b[279] == nullptr);
        assert(manager->bindings.tables[2][5] == &b0); // bindings not cleared
        assert(vs0.release_calls == 0 && ps0.release_calls == 0);
        assert(manager->shaders[0].vertex_shader == nullptr &&
               manager->shaders[0].vertex_constants == nullptr &&
               manager->shaders[0].pixel_shader == nullptr &&
               manager->shaders[0].pixel_constants == nullptr);
        assert(manager->unknown_header[0] == 0x11223344u &&
               manager->unknown_header[1] == 0x55667788u);

        // Repeated release is safe.
        seq.clear();
        release_shader_manager(*manager);
        assert((seq == std::vector<std::string>{"binding"}));
    }

    // 9. source-200: init_glass_shader
    {
        static const char kGHandles[14] = {1};
        const char* v_names[] = {
            "matWorldViewProj", "matWorld", "matWorldInverse",
            "cameraPos", "matInvView", "lightDir"
        };
        const char* p_names[] = {
            "lightAmbient", "lightDiffuse", "lightSpecular",
            "s_reflectionStrength", "s_glassColor", "g_reflectionColor",
            "g_illuminateColor", "s_cubeColor"
        };
        MockConstantTable vtab{}, ptab1{}, ptab2{};
        init_mock_table(vtab);
        init_mock_table(ptab1);
        init_mock_table(ptab2);
        vtab.count = 6;
        for (int i = 0; i < 6; ++i) {
            vtab.handles[i] = &kGHandles[i];
            vtab.names[i] = v_names[i];
        }
        ptab1.count = 8;
        ptab2.count = 8;
        for (int i = 0; i < 8; ++i) {
            ptab1.handles[i] = &kGHandles[6 + i];
            ptab1.names[i] = p_names[i];
            ptab2.handles[i] = &kGHandles[6 + i];
            ptab2.names[i] = (i == 7) ? "s_cubeColor" : nullptr;
        }

        ShaderProgramEntry table[16]{};
        table[12] = {0x1111u, &vtab.base, 0x2222u, &ptab1.base};

        struct GlassHookCtx {
            GlassShader* shader;
            ConstantTable* swapped_pixel;
            std::vector<std::string> order;
            bool common_called = false;
        };
        GlassShader glass{};
        // Poison fields to verify untouched vs cleared.
        glass.unknown_80 = 0xaaaa0080u;
        for (int i = 0; i < 4; ++i) glass.unknown_dc[i] = 0xbbbb00dcu + static_cast<std::uint32_t>(i);
        glass.padding_f9[0] = 0x11u;
        glass.padding_f9[1] = 0x22u;
        glass.padding_f9[2] = 0x33u;

        GlassHookCtx ctx{&glass, &ptab2.base, {}, false};
        ShaderCtorHooks hooks{};
        hooks.programs = table;
        hooks.program_count = 16;
        hooks.user_data = &ctx;
        hooks.lookup_parameter = [](ConstantTable* tbl, const char* name, void* ud) -> ParameterHandle {
            auto* c = static_cast<GlassHookCtx*>(ud);
            c->order.emplace_back(name);
            // Mutate pixel_constants right after g_illuminateColor to test reload before s_cubeColor.
            if (std::strcmp(name, "g_illuminateColor") == 0) {
                c->shader->pixel_constants = c->swapped_pixel;
            }
            return lookup_shader_parameter(tbl, name);
        };
        hooks.init_common = [](ShaderBase& base,
                               ConstantTable* vc,
                               ConstantTable* pc,
                               ParameterHandle*,
                               void* obj,
                               void* ud) {
            auto* c = static_cast<GlassHookCtx*>(ud);
            assert(obj == c->shader);
            assert(&base == &c->shader->base);
            assert(vc == c->shader->vertex_constants);
            assert(pc == c->swapped_pixel);
            c->common_called = true;
        };

        // Wrapping index 0xf000000c -> 12
        init_glass_shader(glass, 0xf000000cu, "glass_name", 77u, hooks);
        assert(glass.base.vtable == kWsShaderGlassVtable);
        assert(std::strcmp(glass.name, "glass_name") == 0);
        assert(glass.shader_index == 0xf000000cu);
        assert(glass.argument == 77u);
        assert(glass.reserved_5c == 0u && glass.unknown_f0 == 0u &&
               glass.member_f4 == 0u && glass.flag_f8 == 0u);
        assert(glass.vertex_shader == 0x1111u && glass.pixel_shader == 0x2222u);
        assert_identity_4x4(glass.transform);
        assert(glass.reflection_color == &kGHandles[11]);
        assert(glass.illuminate_color == &kGHandles[12]);
        assert(glass.cube_color == &kGHandles[13]);
        assert(ptab2.events.size() > 0); // s_cubeColor used swapped ptab2
        assert(glass.unknown_80 == 0xaaaa0080u);
        for (int i = 0; i < 4; ++i) assert(glass.unknown_dc[i] == 0xbbbb00dcu + static_cast<std::uint32_t>(i));
        assert(glass.padding_f9[0] == 0x11u && glass.padding_f9[1] == 0x22u && glass.padding_f9[2] == 0x33u);
        assert(ctx.common_called);
        assert((ctx.order == std::vector<std::string>{
            "matWorldViewProj", "matWorld", "matWorldInverse", "cameraPos", "matInvView", "lightDir",
            "lightAmbient", "lightDiffuse", "lightSpecular", "s_reflectionStrength", "s_glassColor",
            "g_reflectionColor", "g_illuminateColor", "s_cubeColor"
        }));
    }

    // 10. source-203: init_normal_mapped_shader
    {
        ShaderProgramEntry entries[0x60]{};
        entries[0x53] = {0x31u, nullptr, 0x32u, nullptr};
        entries[0x5b] = {0x41u, nullptr, 0x42u, nullptr};

        std::vector<std::string> order;
        NormalMappedShader nm{};
        for (int i = 0; i < 12; ++i) nm.unknown_c4[i] = 0xc400u + static_cast<std::uint32_t>(i);
        nm.unknown_10c = 0x10ccu;
        nm.padding[0] = 0x5au;
        nm.padding[1] = 0xa5u;

        ShaderCtorHooks hooks{};
        hooks.programs = entries;
        hooks.program_count = 0x60;
        hooks.user_data = &order;
        hooks.lookup_parameter = [](ConstantTable*, const char* name, void* ud) -> ParameterHandle {
            static_cast<std::vector<std::string>*>(ud)->emplace_back(name);
            return name;
        };

        init_normal_mapped_shader(nm, 0x53u, "nm", 9u, hooks);
        assert(nm.base.vtable == kWsShaderNormalMappedVtable);
        assert(nm.is_index_53 == 1u && nm.is_index_5b == 0u);
        assert_identity_4x4(nm.transform);
        assert((order == std::vector<std::string>{
            "matWorldViewProj", "matWorld", "matWorldInverse", "cameraPos",
            "lightDir", "lightDir2", "lightDir3",
            "lightAmbient", "lightDiffuse", "lightSpecular",
            "lightPoints", "g_lightFalloffDistance", "g_attenuationFactor",
            "g_dirtScale", "g_dirtColor", "g_screenSpaceUVAdjust"
        }));
        for (int i = 0; i < 12; ++i) assert(nm.unknown_c4[i] == 0xc400u + static_cast<std::uint32_t>(i));
        assert(nm.unknown_10c == 0x10ccu);
        assert(nm.padding[0] == 0x5au && nm.padding[1] == 0xa5u);

        init_normal_mapped_shader(nm, 0x5bu, "nm", 0u, hooks);
        assert(nm.is_index_53 == 0u && nm.is_index_5b == 1u);

        // Wrapping alias 0x80000053 resolves program[0x53], but raw index != 0x53 -> flag is 0!
        init_normal_mapped_shader(nm, 0x80000053u, "nm", 0u, hooks);
        assert(nm.vertex_shader == 0x31u);
        assert(nm.is_index_53 == 0u && nm.is_index_5b == 0u);
    }

    // 11. source-249: init_shadow_draw_shader
    {
        ShaderProgramEntry entries[128]{};
        static const char kSdTokens[3] = {1, 2, 3};
        MockConstantTable vt{}, pt{};
        init_mock_table(vt);
        init_mock_table(pt);
        vt.count = 2;
        vt.handles[0] = &kSdTokens[0];
        vt.names[0] = "matWorldViewProj";
        vt.handles[1] = &kSdTokens[1];
        vt.names[1] = "texelOffset";
        pt.count = 1;
        pt.handles[0] = &kSdTokens[2];
        pt.names[0] = "texelOffset";

        entries[119] = {0x7701u, &vt.base, 0x7702u, &pt.base};
        ShadowDrawShader sd{};
        sd.unknown_64 = 0xdeadbeefu;
        sd.unknown_68 = 0xdeadbeefu;
        ShaderCtorHooks hooks{};
        hooks.programs = entries;
        hooks.program_count = 128;

        // Wrapping index 0x80000077 -> 119
        init_shadow_draw_shader(sd, 0x80000077u, hooks);
        assert(sd.base.vtable == kWsShaderShadowDrawVtable);
        assert(sd.unknown_64 == 0u && sd.unknown_68 == 0u);
        assert(sd.shader_index == 0x80000077u);
        assert(sd.vertex_shader == 0x7701u && sd.pixel_shader == 0x7702u);
        assert(sd.world_view_projection == &kSdTokens[0]);
        assert(sd.vertex_texel_offset == &kSdTokens[1]);
        assert(sd.pixel_texel_offset == &kSdTokens[2]);
    }

    // 12. source-251: init_car_lights_shader
    {
        static const char kClTokens[2] = {1, 2};
        MockConstantTable vt{}, pt{};
        init_mock_table(vt);
        init_mock_table(pt);
        vt.count = 1;
        vt.handles[0] = &kClTokens[0];
        vt.names[0] = "matWorldViewProj";
        pt.count = 1;
        pt.handles[0] = &kClTokens[1];
        pt.names[0] = "lightColour";

        ShaderProgramEntry entry{0xaa01u, &vt.base, 0xaa02u, &pt.base};
        ShaderCtorHooks hooks{};
        hooks.fixed_program = &entry;
        CarLightsShader cl{};
        init_car_lights_shader(cl, 0xdeadbeefu, hooks);
        assert(cl.base.vtable == kWsShaderCarLightsVtable);
        assert(cl.variant == 0xdeadbeefu);
        assert_identity_4x4(cl.transform);
        assert(cl.world_view_projection == &kClTokens[0]);
        assert(cl.light_colour == &kClTokens[1]);
        assert(vt.events.size() == 1 && vt.events[0].op == "by_name");
        assert(pt.events.size() == 1 && pt.events[0].op == "by_name");
    }

    // 13. source-252: init_car_glass_shader
    {
        static const char kCgTokens[5] = {1, 2, 3, 4, 5};
        MockConstantTable vt{}, pt1{}, pt2{};
        init_mock_table(vt);
        init_mock_table(pt1);
        init_mock_table(pt2);
        vt.count = 3;
        vt.handles[0] = &kCgTokens[0];
        vt.names[0] = "matWorldViewProj";
        vt.handles[1] = &kCgTokens[1];
        vt.names[1] = "matInvView";
        vt.handles[2] = &kCgTokens[2];
        vt.names[2] = "vCameraPos";
        pt1.count = 1;
        pt1.handles[0] = &kCgTokens[3];
        pt1.names[0] = "diffuse";
        pt2.count = 1;
        pt2.handles[0] = &kCgTokens[4];
        pt2.names[0] = "reflectiveness";

        struct CgCtx {
            CarGlassShader* shader;
            ConstantTable* next_pt;
        };
        CarGlassShader cg{};
        cg.padding_5a[0] = 0x77u;
        cg.padding_5a[1] = 0x88u;
        CgCtx ctx{&cg, &pt2.base};
        pt1.hook_ctx = &ctx;
        pt1.on_query = [](MockConstantTable* self, const char* name) {
            if (std::strcmp(name, "diffuse") == 0) {
                auto* c = static_cast<CgCtx*>(self->hook_ctx);
                c->shader->pixel_parameters = c->next_pt;
            }
        };

        ShaderProgramEntry entry{0xbb01u, &vt.base, 0xbb02u, &pt1.base};
        ShaderCtorHooks hooks{};
        hooks.fixed_program = &entry;
        // Raw non-canonical byte flags 0x7f, 0xff must be stored verbatim!
        init_car_glass_shader(cg, 0x7fu, 0xffu, hooks);
        assert(cg.base.vtable == kWsShaderCarGlassVtable);
        assert(cg.flag_58 == 0x7fu && cg.flag_59 == 0xffu);
        assert(cg.padding_5a[0] == 0x77u && cg.padding_5a[1] == 0x88u);
        assert(cg.member_5c == 0u && cg.unknown_b4 == 0u);
        assert_identity_4x4(cg.transform);
        assert(cg.world_view_projection == &kCgTokens[0]);
        assert(cg.inverse_view == &kCgTokens[1]);
        assert(cg.camera_position == &kCgTokens[2]);
        assert(cg.diffuse == &kCgTokens[3]);
        assert(cg.reflectiveness == &kCgTokens[4]);
    }

    // 14. source-253: init_sea_shader
    {
        static const char kSeaTokens[11] = {1};
        const char* v_names[] = {
            "matWorldViewProj", "matWorld", "gTimer",
            "gBumpScale", "gTextureScale", "gWaveScale", "gBumpSpeed"
        };
        const char* p_names[] = {
            "eyePositionWS", "g_sunAng", "g_ambientColor", "g_specularColor"
        };
        MockConstantTable vt{}, pt{};
        init_mock_table(vt);
        init_mock_table(pt);
        vt.count = 7;
        for (int i = 0; i < 7; ++i) {
            vt.handles[i] = &kSeaTokens[i];
            vt.names[i] = v_names[i];
        }
        pt.count = 4;
        for (int i = 0; i < 4; ++i) {
            pt.handles[i] = &kSeaTokens[7 + i];
            pt.names[i] = p_names[i];
        }

        struct SeaCtx {
            SeaShader* shader;
            ParameterHandle observed_ambient = nullptr;
            ParameterHandle observed_specular = nullptr;
            bool common_called = false;
        };
        SeaShader sea{};
        sea.untouched_tail[0] = 0x12u;
        sea.untouched_tail[1] = 0x34u;
        sea.untouched_tail[2] = 0x56u;
        SeaCtx ctx{&sea};
        vt.hook_ctx = &ctx;
        vt.on_query = [](MockConstantTable* self, const char* name) {
            if (std::strcmp(name, "gWaveScale") == 0) {
                auto* c = static_cast<SeaCtx*>(self->hook_ctx);
                // Ambient & specular must already occupy common_handles[9] and [11]!
                c->observed_ambient = c->shader->common_handles[9];
                c->observed_specular = c->shader->common_handles[11];
            }
        };

        ShaderProgramEntry entry{0xcc01u, &vt.base, 0xcc02u, &pt.base};
        ShaderCtorHooks hooks{};
        hooks.fixed_program = &entry;
        hooks.user_data = &ctx;
        hooks.init_common = [](ShaderBase&,
                               ConstantTable*,
                               ConstantTable*,
                               ParameterHandle* common,
                               void*,
                               void* ud) {
            auto* c = static_cast<SeaCtx*>(ud);
            assert(common[9] == &kSeaTokens[9]);
            assert(common[11] == &kSeaTokens[10]);
            common[9] = "overwritten9";
            common[11] = "overwritten11";
            c->common_called = true;
        };

        init_sea_shader(sea, hooks);
        assert(sea.base.vtable == kWsShaderSeaVtable);
        assert(sea.state_58 == 0u && sea.state_80 == 0u &&
               sea.state_84 == 0u && sea.flag_c8 == 0u);
        assert(sea.untouched_tail[0] == 0x12u && sea.untouched_tail[1] == 0x34u &&
               sea.untouched_tail[2] == 0x56u);
        assert_identity_4x4(sea.matrix);
        assert(ctx.observed_ambient == &kSeaTokens[9]);
        assert(ctx.observed_specular == &kSeaTokens[10]);
        assert(ctx.common_called);
        assert(std::strcmp(sea.common_handles[9], "overwritten9") == 0);
        assert(std::strcmp(sea.common_handles[11], "overwritten11") == 0);
        assert(sea.wave_scale == &kSeaTokens[5]);
        assert(sea.bump_speed == &kSeaTokens[6]);
    }

    // 15. source-383: notify_shader_bindings_slot12
    {
        auto bindings = std::make_unique<ShaderBindings>();
        struct NotifyCtx {
            ShaderBindings* grid;
            std::vector<int> order;
            ShaderBinding* injected;
        };
        NotifyCtx ctx{bindings.get(), {}, nullptr};
        struct NotifyItem {
            int id;
            NotifyCtx* ctx;
            bool mutate;
        };
        auto on_notify = [](ShaderBinding* b) {
            auto* item = static_cast<NotifyItem*>(b->user_data);
            item->ctx->order.push_back(item->id);
            if (item->mutate) {
                item->ctx->grid->tables[1][0] = item->ctx->injected;
            }
        };
        NotifyItem it0{1, &ctx, true}, it_inj{2, &ctx, false}, it_end{3, &ctx, false};
        ShaderBinding b0{nullptr, &it0, on_notify};
        ShaderBinding b_inj{nullptr, &it_inj, on_notify};
        ShaderBinding b_end{nullptr, &it_end, on_notify};
        ctx.injected = &b_inj;

        bindings->tables[0][0] = &b0;
        bindings->tables[5][279] = &b_end;
        bindings->tables[4][279] = &b_end; // shared alias invoked twice

        notify_shader_bindings_slot12(*bindings);
        assert((ctx.order == std::vector<int>{1, 2, 3, 3}));
        assert(bindings->tables[0][0] == &b0);
        assert(bindings->tables[1][0] == &b_inj);
    }

    // 16. source-570: select_shader_slot
    {
        void* backing[260]{};
        for (int i = 0; i < 260; ++i) {
            backing[i] = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x10000u + i * 0x101u));
        }
        backing[0] = nullptr;
        ShaderSlotTable slot_table{backing + 1, 0u, 0u};

        // Both overrides zero: normal and wrapped indices (including -1 -> backing[0]).
        assert(select_shader_slot(slot_table, 0u) == backing[1]);
        assert(select_shader_slot(slot_table, 0x40000000u) == backing[1]);
        assert(select_shader_slot(slot_table, 0x80000001u) == backing[2]);
        assert(select_shader_slot(slot_table, 0xc00000e5u) == backing[230]);
        assert(select_shader_slot(slot_table, 0xffffffffu) == backing[0]);

        // second_override selects slots[229].
        slot_table.second_override = 0x80u;
        assert(select_shader_slot(slot_table, 5u) == backing[230]);

        // first_override takes precedence over second_override and selects slots[228].
        slot_table.first_override = 1u;
        assert(select_shader_slot(slot_table, 5u) == backing[229]);
    }

    // 17. source-197: destroy_device & release_device_queries
    {
        auto dev = std::make_unique<DeviceResources>();
        std::memset(dev->unknown_000, 0x11, sizeof(dev->unknown_000));
        std::memset(dev->unknown_080, 0x22, sizeof(dev->unknown_080));
        std::memset(dev->unknown_208, 0x33, sizeof(dev->unknown_208));
        std::memset(dev->unknown_230, 0x44, sizeof(dev->unknown_230));
        std::memset(dev->unknown_294, 0x55, sizeof(dev->unknown_294));
        std::memset(dev->unknown_31c, 0x66, sizeof(dev->unknown_31c));
        std::memset(dev->unknown_44c, 0x77, sizeof(dev->unknown_44c));
        for (int i = 0; i < 4; ++i) dev->state_220[i] = 0x99u + static_cast<std::uint32_t>(i);

        std::vector<int> log;
        MockResource q[2][3];
        for (int g = 0; g < 2; ++g) {
            for (int k = 0; k < 3; ++k) {
                init_mock_resource(q[g][k], 100 + g * 10 + k, &log);
                dev->queries_470[g][k] = &q[g][k].base;
            }
        }
        MockResource r290, r28c, r204, r298[33], r21c, r218, r214;
        MockResource r420[4], r430, r438, r434, r440, r43c, r448, r444;
        MockResource r078, r07c, r070, r074;
        init_mock_resource(r290, 200, &log); dev->resource_290 = &r290.base;
        init_mock_resource(r28c, 201, &log); dev->resource_28c = &r28c.base;
        init_mock_resource(r204, 202, &log); dev->resource_204 = &r204.base;
        for (int i = 0; i < 33; ++i) {
            init_mock_resource(r298[i], 300 + i, &log);
            dev->resources_298[i] = &r298[i].base;
        }
        init_mock_resource(r21c, 400, &log); dev->resource_21c = &r21c.base;
        init_mock_resource(r218, 401, &log); dev->resource_218 = &r218.base;
        init_mock_resource(r214, 402, &log); dev->resource_214 = &r214.base;
        for (int i = 0; i < 4; ++i) {
            init_mock_resource(r420[i], 500 + i, &log);
            dev->resources_420[i] = &r420[i].base;
        }
        init_mock_resource(r430, 600, &log); dev->resource_430 = &r430.base;
        init_mock_resource(r438, 601, &log); dev->resource_438 = &r438.base;
        init_mock_resource(r434, 602, &log); dev->resource_434 = &r434.base;
        init_mock_resource(r440, 603, &log); dev->resource_440 = &r440.base;
        init_mock_resource(r43c, 604, &log); dev->resource_43c = &r43c.base;
        init_mock_resource(r448, 605, &log); dev->resource_448 = &r448.base;
        init_mock_resource(r444, 606, &log); dev->resource_444 = &r444.base;
        init_mock_resource(r078, 700, &log); dev->resource_078 = &r078.base;
        init_mock_resource(r07c, 701, &log); dev->resource_07c = &r07c.base;
        init_mock_resource(r070, 702, &log); dev->resource_070 = &r070.base;
        init_mock_resource(r074, 703, &log); dev->resource_074 = &r074.base;

        destroy_device(*dev);
        std::vector<int> expected{
            102, 101, 100, 112, 111, 110,
            200, 201, 202
        };
        for (int i = 0; i < 33; ++i) expected.push_back(300 + i);
        expected.insert(expected.end(), {
            400, 401, 402,
            502, 500, 503, 501,
            600, 601, 602, 603, 604, 605, 606,
            700, 701, 702, 703
        });
        assert(log == expected);
        for (int i = 0; i < 4; ++i) assert(dev->state_220[i] == 0u);
        assert(dev->resource_074 == nullptr && dev->resource_204 == nullptr);
        assert(dev->unknown_000[0] == 0x11 && dev->unknown_44c[0] == 0x77);

        // Load-before-clear mutation check: releasing r290 replaces r28c with r28c_new.
        log.clear();
        MockResource r28c_new;
        init_mock_resource(r28c_new, 999, &log);
        struct MutCtx { DeviceResources* dev; ComResource* next; };
        MutCtx mctx{dev.get(), &r28c_new.base};
        r290.hook_ctx = &mctx;
        r290.on_release = [](MockResource* self) {
            auto* mc = static_cast<MutCtx*>(self->hook_ctx);
            mc->dev->resource_28c = mc->next;
        };
        dev->resource_290 = &r290.base;
        dev->resource_28c = &r28c.base;
        destroy_device(*dev);
        assert((log == std::vector<int>{200, 999}));
        assert(dev->resource_28c == nullptr && dev->resource_290 == nullptr);
    }

    // 18. source-218: reset_device_defaults
    {
        const std::uint32_t fills[] = {0u, 0xffffffffu, 0x55555555u, 0xaaaaaaaau, 0x13579bdfu};
        std::uint32_t rng = 0x2468ace1u;
        for (std::uint32_t fill : fills) {
            DeviceCachedState s{};
            for (std::size_t i = 0; i < DeviceCachedState::kWordCount; ++i) {
                s.words[i] = (fill == 0x13579bdfu) ? xorshift32(rng) : fill;
            }
            const DeviceCachedState before = s;
            reset_device_defaults(s);

            // Spot-check key scalars, float bit patterns, sentinels, and array bounds.
            assert(s.words[0x4f8u / 4u] == 0u && s.words[0x4fcu / 4u] == 3u);
            assert(s.words[0x570u / 4u] == 0x3f800000u && s.words[0x574u / 4u] == 0x3f800000u);
            assert(s.words[0x5c4u / 4u] == 0xffffffffu && s.words[0x764u / 4u] == 0xffffffffu);
            assert(s.words[0x744u / 4u] == 0x42800000u && s.words[0x774u / 4u] == 0x42800000u);
            assert(s.words[0x7b4u / 4u] == 0x3f800000u && s.words[0x820u / 4u] == 1u);
            assert(s.words[0xa64u / 4u] == 0xffffffffu && s.words[0xa68u / 4u] == 0u);
            assert(s.words[0xa6cu / 4u] == 0u && s.words[0xa70u / 4u] == 0u);
            for (std::size_t i = 0; i < 16u; ++i) {
                assert(s.words[0x824u / 4u + i] == 1u);
                assert(s.words[0x864u / 4u + i] == 1u);
                assert(s.words[0x8a4u / 4u + i] == 0u);
                assert(s.words[0x8e4u / 4u + i] == 1u);
                assert(s.words[0x924u / 4u + i] == 1u);
                assert(s.words[0x964u / 4u + i] == 1u);
                assert(s.words[0x9acu / 4u + i] == 0u);
                assert(s.words[0x9ecu / 4u + i] == 0u);
            }
            // Untouched gaps and prefix must remain identical to before.
            for (std::size_t w = 0; w < 0x4f8u / 4u; ++w) {
                assert(s.words[w] == before.words[w]);
            }
            assert(s.words[0x9a4u / 4u] == before.words[0x9a4u / 4u]);
            assert(s.words[0x9a8u / 4u] == before.words[0x9a8u / 4u]);
            for (std::size_t off = 0xa2cu; off < 0xa64u; off += 4u) {
                assert(s.words[off / 4u] == before.words[off / 4u]);
            }
        }
    }

    // 19. source-458: clear_device_texture_cache
    {
        // All zero with null device must not dereference device.
        DeviceTextureCache empty{};
        clear_device_texture_cache(empty, 0xffffffffu);

        // Live device swap + future cancel/enable + repopulating past stage.
        MockGraphicsDevice g1{}, g2{};
        init_mock_graphics(g1, 1);
        init_mock_graphics(g2, 2);
        DeviceTextureCache cache{&g1.base, {}};
        cache.texture_cache[1] = 0x10u;
        cache.texture_cache[3] = 0x30u;
        cache.texture_cache[5] = 0x50u;
        struct TexCtx {
            DeviceTextureCache* cache;
            GraphicsDevice* next_dev;
        } tctx{&cache, &g2.base};
        g1.hook_ctx = &tctx;
        g1.on_step = [](MockGraphicsDevice* dev, const char*, std::uint32_t stage) {
            auto* c = static_cast<TexCtx*>(dev->hook_ctx);
            if (stage == 1u) {
                c->cache->device = c->next_dev;
                c->cache->texture_cache[3] = 0u;   // cancel future stage 3
                c->cache->texture_cache[15] = 1u;  // enable future stage 15
                c->cache->texture_cache[0] = 0x9u; // repopulate past stage 0 (stays 0x9)
            }
        };

        clear_device_texture_cache(cache, 42u);
        assert((g1.set_texture_calls == std::vector<std::pair<int, std::uint32_t>>{{1, 1u}}));
        assert((g2.set_texture_calls == std::vector<std::pair<int, std::uint32_t>>{
            {2, 5u}, {2, 15u}
        }));
        assert(cache.texture_cache[0] == 0x9u);
        for (std::size_t i = 1; i < 16u; ++i) assert(cache.texture_cache[i] == 0u);
    }

    // 20. source-586: cleanup_pending_targets
    {
        DevicePendingTargets pt{};
        pt.pending = 1u;
        pt.bound = 1u;
        pt.mode = 2u;
        pt.bound_mode = 3u;
        pt.viewport = {10u, 20u, 300u, 400u, 0.25f, 0.75f};

        std::vector<int> log;
        MockResource res[6];
        for (int i = 0; i < 6; ++i) {
            init_mock_resource(res[i], i, &log);
            pt.resources[i] = &res[i].base;
        }
        cleanup_pending_targets(pt);
        assert((log == std::vector<int>{5, 4, 3, 2, 1, 0}));
        for (int i = 0; i < 6; ++i) assert(pt.resources[i] == nullptr);
        assert(pt.viewport.x == 0u && pt.viewport.y == 0u &&
               pt.viewport.width == 0u && pt.viewport.height == 0u &&
               pt.viewport.min_depth == 0.0f && pt.viewport.max_depth == 0.0f);
        assert(pt.pending == 1u && pt.bound == 1u && pt.mode == 2u && pt.bound_mode == 3u);
    }

    // 21 & 22. source-589 (prepare_pending_targets) & source-588 (bind_pending_targets)
    {
        MockGraphicsDevice gfx{};
        init_mock_graphics(gfx, 1);
        MockResource tex0, tex1, surf0, surf1, depth, readback;
        std::vector<int> rel_log;
        init_mock_resource(tex0, 0, &rel_log);
        init_mock_resource(tex1, 1, &rel_log);
        init_mock_resource(surf0, 2, &rel_log);
        init_mock_resource(surf1, 3, &rel_log);
        init_mock_resource(depth, 4, &rel_log);
        init_mock_resource(readback, 5, &rel_log);
        tex0.surface_result = &surf0.base;
        tex1.surface_result = &surf1.base;
        gfx.tex0 = &tex0.base;
        gfx.tex1 = &tex1.base;
        gfx.depth = &depth.base;
        gfx.readback = &readback.base;

        // pending == 0 early exit does not prepare or clear anything.
        DevicePendingTargets t{};
        t.pending = 0u;
        t.mode = 1u;
        t.graphics = &gfx.base;
        t.requested_width = 1600u;
        assert(!bind_pending_targets(t));
        assert(gfx.ops.empty());

        // Mode 0 clamps width 9000 -> 8192, height = (8192 * 9) >> 4 = 4608, ignores huge color_index.
        t.pending = 1u;
        t.mode = 0u;
        t.color_index = 999u;
        t.requested_width = 9000u;
        t.color_format = 21u;
        t.depth_format = 75u;
        assert(bind_pending_targets(t));
        assert(t.pending == 0u && t.bound == 1u && t.bound_mode == 0u);
        assert(t.resources[0] == &tex0.base && t.resources[1] == nullptr);
        assert(t.resources[2] == &surf0.base && t.resources[3] == nullptr);
        assert(t.resources[4] == &depth.base && t.resources[5] == &readback.base);
        assert(t.viewport.width == 8192u && t.viewport.height == 4608u &&
               t.viewport.min_depth == 0.0f && t.viewport.max_depth == 1.0f);
        assert(gfx.bound_rt == &surf0.base && gfx.bound_depth == &depth.base);
        assert(gfx.bound_vp.width == 8192u && gfx.bound_vp.height == 4608u);

        // Mode 1 binds resources[2 + color_index] and creates all 6 resources.
        init_mock_graphics(gfx, 1);
        DevicePendingTargets t2{};
        t2.pending = 1u;
        t2.mode = 1u;
        t2.color_index = 1u;
        t2.requested_width = 15u; // height = (15 * 9) >> 4 = 8
        t2.graphics = &gfx.base;
        assert(bind_pending_targets(t2));
        assert(t2.bound == 1u && t2.bound_mode == 1u);
        assert(t2.viewport.width == 15u && t2.viewport.height == 8u);
        assert(gfx.bound_rt == &surf1.base);

        // Bind failure on set_viewport cleans up all 6 resources and leaves bound = 0.
        init_mock_graphics(gfx, 1);
        rel_log.clear();
        gfx.set_vp_hr = -1;
        DevicePendingTargets t_fail{};
        t_fail.pending = 1u;
        t_fail.mode = 1u;
        t_fail.color_index = 1u;
        t_fail.requested_width = 1280u;
        t_fail.graphics = &gfx.base;
        assert(!bind_pending_targets(t_fail));
        assert(t_fail.pending == 0u && t_fail.bound == 0u);
        assert((rel_log == std::vector<int>{5, 4, 3, 2, 1, 0}));
        for (int i = 0; i < 6; ++i) assert(t_fail.resources[i] == nullptr);

        // Prepare failure at depth step releases created textures & surfaces in descending order.
        init_mock_graphics(gfx, 1);
        rel_log.clear();
        gfx.create_depth_hr = -1;
        DevicePendingTargets p_fail{};
        p_fail.mode = 1u;
        p_fail.requested_width = 1600u;
        p_fail.graphics = &gfx.base;
        assert(!prepare_pending_targets(p_fail));
        assert((rel_log == std::vector<int>{3, 2, 1, 0}));
        for (int i = 0; i < 6; ++i) assert(p_fail.resources[i] == nullptr);
    }

    std::cout << "PASS: subsystems/render all 22 shader and device behavioral suites\n";
    return 0;
}

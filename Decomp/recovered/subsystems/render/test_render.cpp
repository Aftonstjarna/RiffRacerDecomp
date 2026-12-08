#include "render.hpp"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <memory>
#include <string>
#include <array>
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
    std::int32_t create_vb_hr = 0;
    std::int32_t create_ib_hr = 0;
    std::int32_t create_query_hr[6]{};
    int tex_create_count = 0;
    int query_create_count = 0;
    int add_ref_calls = 0;
    int release_calls = 0;
    bool write_vb_out = true;
    bool write_ib_out = true;
    ComResource* tex0 = nullptr;
    ComResource* tex1 = nullptr;
    ComResource* depth = nullptr;
    ComResource* readback = nullptr;
    ComResource* vb_out = nullptr;
    ComResource* ib_out = nullptr;
    ComResource* query_outs[6]{};
    bool write_query_out[6]{true, true, true, true, true, true};
    ComResource* bound_rt = nullptr;
    ComResource* bound_depth = nullptr;
    DeviceViewport bound_vp{};
    std::uint32_t last_vb_bytes = 0;
    std::uint32_t last_vb_usage = 0;
    std::uint32_t last_ib_bytes = 0;
    std::uint32_t last_ib_usage = 0;
    std::uint32_t last_ib_format = 0;
    std::vector<std::uint32_t> query_types;
    std::vector<ComResource**> query_dests;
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

std::uint32_t mock_dev_add_ref(GraphicsDevice* self) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    ++g->add_ref_calls;
    g->ops.push_back("dev_add_ref");
    if (g->on_step != nullptr) {
        g->on_step(g, "dev_add_ref", 0u);
    }
    return static_cast<std::uint32_t>(g->add_ref_calls);
}

std::uint32_t mock_dev_release(GraphicsDevice* self) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    ++g->release_calls;
    g->ops.push_back("dev_release:" + std::to_string(g->id));
    if (g->on_step != nullptr) {
        g->on_step(g, "dev_release", static_cast<std::uint32_t>(g->id));
    }
    return 0u;
}

std::int32_t mock_create_vb(GraphicsDevice* self,
                            std::uint32_t length,
                            std::uint32_t usage,
                            std::uint32_t fvf,
                            std::uint32_t pool,
                            ComResource** out_buffer,
                            void* shared_handle) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    assert(fvf == 0u && pool == 0u && shared_handle == nullptr);
    g->last_vb_bytes = length;
    g->last_vb_usage = usage;
    g->ops.push_back("create_vb");
    if (g->on_step != nullptr) {
        g->on_step(g, "create_vb", length);
    }
    if (g->write_vb_out) {
        *out_buffer = g->vb_out;
    }
    return g->create_vb_hr;
}

std::int32_t mock_create_ib(GraphicsDevice* self,
                            std::uint32_t length,
                            std::uint32_t usage,
                            std::uint32_t format,
                            std::uint32_t pool,
                            ComResource** out_buffer,
                            void* shared_handle) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    assert(pool == 0u && shared_handle == nullptr);
    g->last_ib_bytes = length;
    g->last_ib_usage = usage;
    g->last_ib_format = format;
    g->ops.push_back("create_ib");
    if (g->on_step != nullptr) {
        g->on_step(g, "create_ib", length);
    }
    if (g->write_ib_out) {
        *out_buffer = g->ib_out;
    }
    return g->create_ib_hr;
}

std::int32_t mock_create_query(GraphicsDevice* self,
                               std::uint32_t query_type,
                               ComResource** out_query) {
    auto* g = static_cast<MockGraphicsDevice*>(self->user_data);
    const int idx = g->query_create_count++;
    g->query_types.push_back(query_type);
    g->query_dests.push_back(out_query);
    g->ops.push_back("create_query:" + std::to_string(g->id) + ":" + std::to_string(query_type));
    if (idx < 6 && g->write_query_out[idx]) {
        *out_query = g->query_outs[idx];
    }
    if (g->on_step != nullptr) {
        g->on_step(g, "create_query", static_cast<std::uint32_t>(idx));
    }
    return (idx < 6) ? g->create_query_hr[idx] : 0;
}

const GraphicsDeviceVtable kMockGraphicsVtable{
    mock_create_texture,
    mock_create_depth,
    mock_create_readback,
    mock_set_rt,
    mock_set_depth,
    mock_set_vp,
    mock_set_tex,
    mock_dev_add_ref,
    mock_dev_release,
    mock_create_vb,
    mock_create_ib,
    mock_create_query,
};

void init_mock_graphics(MockGraphicsDevice& g, int id) {
    g.base.vtable = &kMockGraphicsVtable;
    g.base.user_data = &g;
    g.id = id;
    g.ops.clear();
    g.set_texture_calls.clear();
    g.query_types.clear();
    g.query_dests.clear();
    g.tex_create_count = 0;
    g.query_create_count = 0;
    g.add_ref_calls = 0;
    g.release_calls = 0;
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

    // 23. source-31: release_query_slots / release_device_queries (all 64 masks, aliasing, mutations)
    {
        // All 64 null/non-null masks with distinct resources.
        for (std::uint32_t mask = 0; mask < 64u; ++mask) {
            DeviceResources dev{};
            std::vector<int> log;
            MockResource q[2][3];
            std::vector<int> expected;
            for (int g = 0; g < 2; ++g) {
                for (int k = 0; k < 3; ++k) {
                    init_mock_resource(q[g][k], g * 10 + k, &log);
                    if ((mask & (1u << (g * 3 + k))) != 0u) {
                        dev.queries_470[g][k] = &q[g][k].base;
                    }
                }
                for (int k = 2; k >= 0; --k) {
                    if ((mask & (1u << (g * 3 + k))) != 0u) {
                        expected.push_back(g * 10 + k);
                    }
                }
            }
            release_device_queries(dev);
            assert(log == expected);
            for (int g = 0; g < 2; ++g) {
                for (int k = 0; k < 3; ++k) {
                    assert(dev.queries_470[g][k] == nullptr);
                }
            }
            // Repeated teardown is a no-op.
            log.clear();
            release_device_queries(dev);
            assert(log.empty());
        }

        // Load-before-clear visibility, next-slot mutation, and past-slot repopulation.
        DeviceResources dev{};
        std::vector<int> log;
        MockResource q2, q1_old, q1_new, q0, q_repop;
        init_mock_resource(q2, 2, &log);
        init_mock_resource(q1_old, 10, &log);
        init_mock_resource(q1_new, 11, &log);
        init_mock_resource(q0, 0, &log);
        init_mock_resource(q_repop, 99, &log);
        struct QueryMutCtx {
            DeviceResources* dev;
            ComResource* q1_new;
            ComResource* q_repop;
            bool saw_q2_present = false;
            bool saw_q2_cleared = false;
        } mctx{&dev, &q1_new.base, &q_repop.base};
        q2.hook_ctx = &mctx;
        q2.on_release = [](MockResource* self) {
            auto* c = static_cast<QueryMutCtx*>(self->hook_ctx);
            c->saw_q2_present = (c->dev->queries_470[0][2] == &self->base);
            c->dev->queries_470[0][1] = c->q1_new; // Must be picked up by next step!
        };
        q1_new.hook_ctx = &mctx;
        q1_new.on_release = [](MockResource* self) {
            auto* c = static_cast<QueryMutCtx*>(self->hook_ctx);
            c->saw_q2_cleared = (c->dev->queries_470[0][2] == nullptr);
            c->dev->queries_470[0][2] = c->q_repop; // Repopulate past slot: preserved!
        };
        dev.queries_470[0][2] = &q2.base;
        dev.queries_470[0][1] = &q1_old.base;
        dev.queries_470[0][0] = &q0.base;
        // Aliased pointer in group 1 must be invoked 3 times.
        dev.queries_470[1][2] = &q0.base;
        dev.queries_470[1][1] = &q0.base;
        dev.queries_470[1][0] = &q0.base;
        release_device_queries(dev);
        assert(mctx.saw_q2_present && mctx.saw_q2_cleared);
        assert((log == std::vector<int>{2, 11, 0, 0, 0, 0}));
        assert(q1_old.release_calls == 0);
        assert(dev.queries_470[0][2] == &q_repop.base);
        assert(dev.queries_470[0][1] == nullptr && dev.queries_470[0][0] == nullptr);
        assert(dev.queries_470[1][2] == nullptr && dev.queries_470[1][1] == nullptr &&
               dev.queries_470[1][0] == nullptr);
    }

    // 24. source-94: create_device_queries (success, S_FALSE, all 6 failure positions, device swap)
    {
        // Full success including S_FALSE (1) and INT32_MAX, verifying exact types 10,10,12,10,10,12.
        MockGraphicsDevice g1{}, g2{};
        init_mock_graphics(g1, 1);
        init_mock_graphics(g2, 2);
        std::vector<int> rel_log;
        MockResource qr[6];
        for (int i = 0; i < 6; ++i) {
            init_mock_resource(qr[i], 100 + i, &rel_log);
            g1.query_outs[i] = &qr[i].base;
            g2.query_outs[i] = &qr[i].base;
        }
        g1.create_query_hr[0] = 0;
        g1.create_query_hr[1] = 1; // S_FALSE succeeds
        g1.create_query_hr[2] = std::numeric_limits<std::int32_t>::max();
        g2.create_query_hr[0] = 0;
        g2.create_query_hr[1] = 1;
        g2.create_query_hr[2] = 0;

        DeviceQueryState qs{};
        qs.device = &g1.base;
        struct SwapCtx {
            DeviceQueryState* qs;
            GraphicsDevice* next;
        } sctx{&qs, &g2.base};
        g1.hook_ctx = &sctx;
        g1.on_step = [](MockGraphicsDevice* dev, const char*, std::uint32_t idx) {
            if (idx == 2u) {
                auto* c = static_cast<SwapCtx*>(dev->hook_ctx);
                c->qs->device = c->next; // Swap device before group 1!
            }
        };

        create_device_queries(qs);
        assert((g1.query_types == std::vector<std::uint32_t>{10u, 10u, 12u}));
        assert((g2.query_types == std::vector<std::uint32_t>{10u, 10u, 12u}));
        assert(g1.query_dests[0] == &qs.queries[0][0] &&
               g1.query_dests[1] == &qs.queries[0][1] &&
               g1.query_dests[2] == &qs.queries[0][2]);
        assert(g2.query_dests[0] == &qs.queries[1][0] &&
               g2.query_dests[1] == &qs.queries[1][1] &&
               g2.query_dests[2] == &qs.queries[1][2]);
        assert(qs.queries[0][0] == &qr[0].base && qs.queries[0][2] == &qr[2].base);
        assert(qs.queries[1][0] == &qr[0].base && qs.queries[1][2] == &qr[2].base);
        assert(rel_log.empty());

        // Every failure position 0..5 stops immediately and releases/nulls all 6 slots.
        const std::int32_t fail_hrs[] = {-1, std::numeric_limits<std::int32_t>::min(),
                                         static_cast<std::int32_t>(0x8876086cu)};
        for (int fail_pos = 0; fail_pos < 6; ++fail_pos) {
            MockGraphicsDevice gf{};
            init_mock_graphics(gf, 9);
            rel_log.clear();
            MockResource pre[6], created[6];
            DeviceQueryState fqs{};
            fqs.device = &gf.base;
            for (int i = 0; i < 6; ++i) {
                init_mock_resource(pre[i], 200 + i, &rel_log);
                init_mock_resource(created[i], 300 + i, &rel_log);
                fqs.queries[i / 3][i % 3] = &pre[i].base;
                gf.query_outs[i] = &created[i].base;
                gf.create_query_hr[i] = (i == fail_pos) ? fail_hrs[fail_pos % 3] : 0;
                gf.write_query_out[i] = (i != fail_pos); // leave pre-existing slot on failed call
            }
            create_device_queries(fqs);
            assert(gf.query_create_count == fail_pos + 1);
            for (int g = 0; g < 2; ++g) {
                for (int k = 0; k < 3; ++k) {
                    assert(fqs.queries[g][k] == nullptr);
                }
            }
            // Expect reverse group release order: (0,2),(0,1),(0,0),(1,2),(1,1),(1,0).
            std::vector<int> expected;
            for (int g = 0; g < 2; ++g) {
                for (int k = 2; k >= 0; --k) {
                    const int slot = g * 3 + k;
                    expected.push_back(slot < fail_pos ? (300 + slot) : (200 + slot));
                }
            }
            assert(rel_log == expected);
        }
    }

    // 25. source-198: update_presentation_parameters
    {
        // Windowed mode: narrower later mode cannot raise height bound; exceeds -> clamps.
        {
            const DisplayMode modes[] = {{1000u, 500u, {}}, {800u, 1200u, {}}};
            PresentationState ps{};
            ps.modes = modes;
            ps.mode_count = 2u;
            ps.requested_width = 900u;
            ps.requested_height = 900u;
            ps.fullscreen = 0u;
            ps.source_274 = 0x1111u;
            ps.source_200 = 0x2222u;
            ps.param_1e8 = 0xdeadbeefu;
            update_presentation_parameters(ps);
            assert(ps.requested_width == 1000u && ps.requested_height == 500u);
            assert(ps.backbuffer_width == 1000u && ps.backbuffer_height == 500u);
            assert(ps.viewport_width_23c == 1000u && ps.viewport_height_240 == 500u);
            assert(ps.viewport_width_244 == 1000u && ps.viewport_height_248 == 500u);
            assert(ps.param_24c == 0x1111u && ps.param_1c8 == 0x2222u);
            assert(ps.windowed_flag == 1u && ps.param_1e8 == 0u);
        }
        // Windowed mode within bounds skips set_viewport_size hook.
        {
            const DisplayMode modes[] = {{1920u, 1080u, {}}};
            PresentationState ps{};
            ps.modes = modes;
            ps.mode_count = 1u;
            ps.requested_width = 1280u;
            ps.requested_height = 720u;
            ps.fullscreen = 0u;
            bool called = false;
            PresentationHooks hooks{};
            hooks.user_data = &called;
            hooks.set_viewport_size = [](PresentationState&, std::uint32_t, std::uint32_t, void* ud) {
                *static_cast<bool*>(ud) = true;
            };
            update_presentation_parameters(ps, hooks);
            assert(!called);
            assert(ps.backbuffer_width == 1280u && ps.backbuffer_height == 720u);
            assert(ps.windowed_flag == 1u);
        }
        // Fullscreen upper candidates must improve BOTH dimensions.
        {
            const DisplayMode modes[] = {{1400u, 900u, {}}, {1300u, 1000u, {}}};
            PresentationState ps{};
            ps.modes = modes;
            ps.mode_count = 2u;
            ps.requested_width = 1200u;
            ps.requested_height = 800u;
            ps.fullscreen = 1u;
            update_presentation_parameters(ps);
            assert(ps.requested_width == 1400u && ps.requested_height == 900u);
            assert(ps.windowed_flag == 0u);
        }
        // Fullscreen UINT32_MAX width acts as 'no upper candidate' sentinel -> falls back to lower (0,0).
        {
            const DisplayMode modes[] = {{0xffffffffu, 900u, {}}};
            PresentationState ps{};
            ps.modes = modes;
            ps.mode_count = 1u;
            ps.requested_width = 1200u;
            ps.requested_height = 800u;
            ps.fullscreen = 1u;
            update_presentation_parameters(ps);
            assert(ps.requested_width == 0u && ps.requested_height == 0u);
        }
        // Fullscreen exact match stops scan and invokes set_viewport_size hook whose mutations reload.
        {
            const DisplayMode modes[] = {{1280u, 720u, {}}, {1920u, 1080u, {}}};
            PresentationState ps{};
            ps.modes = modes;
            ps.mode_count = 2u;
            ps.requested_width = 1280u;
            ps.requested_height = 720u;
            ps.fullscreen = 2u;
            PresentationHooks hooks{};
            hooks.set_viewport_size = [](PresentationState& s, std::uint32_t w, std::uint32_t h, void*) {
                assert(w == 1280u && h == 720u);
                s.requested_width = 640u;
                s.requested_height = 480u;
            };
            update_presentation_parameters(ps, hooks);
            assert(ps.backbuffer_width == 640u && ps.backbuffer_height == 480u);
            assert(ps.viewport_width_244 == 640u && ps.viewport_height_248 == 480u);
            assert(ps.windowed_flag == 0u);
        }
    }

    // 26. source-406: check_minimum_caps
    {
        // Passing caps retain existing diagnostic; warning reflects unsigned VS < 0xfffe0300.
        DeviceCapsState caps{};
        caps.diagnostic = "keep me";
        caps.vertex_shader_version = 0xfffe02ffu;
        caps.pixel_shader_version = 0xffff0300u;
        caps.texture_caps = 0x102u; // POW2 (2) with NONPOW2CONDITIONAL (0x100) passes
        caps.max_texture_width = 4096u;
        caps.max_texture_height = 4096u;
        caps.simultaneous_render_targets = 3u;
        std::uint8_t warn = 0x55u;
        assert(check_minimum_caps(caps, &warn));
        assert(warn == 1u);
        assert(caps.diagnostic == "keep me");

        caps.vertex_shader_version = 0xfffe0300u;
        assert(check_minimum_caps(caps, &warn));
        assert(warn == 0u);

        // Verify all 5 failure branches, exact messages, and range vs terminated wrappers.
        struct CapHookLog {
            std::vector<std::string> calls;
            std::vector<std::uint32_t> counts;
        };
        auto check_fail = [](DeviceCapsState c, const char* expected_reason,
                             std::uint32_t expected_len, bool expect_terminated) {
            CapHookLog log{};
            MinimumCapsHooks hooks{};
            hooks.user_data = &log;
            hooks.assign_range = [](DeviceCapsState& s, const char* t, std::uint32_t n, void* ud) {
                auto* l = static_cast<CapHookLog*>(ud);
                l->calls.push_back("assign_range");
                l->counts.push_back(n);
                s.diagnostic.assign(t, n);
            };
            hooks.append_range = [](DeviceCapsState& s, const char* t, std::uint32_t n, void* ud) {
                auto* l = static_cast<CapHookLog*>(ud);
                l->calls.push_back("append_range");
                l->counts.push_back(n);
                s.diagnostic.append(t, n);
            };
            hooks.assign_terminated = [](DeviceCapsState& s, const char* t, void* ud) {
                auto* l = static_cast<CapHookLog*>(ud);
                l->calls.push_back("assign_terminated");
                s.diagnostic.assign(t);
            };
            hooks.append_terminated = [](DeviceCapsState& s, const char* t, void* ud) {
                auto* l = static_cast<CapHookLog*>(ud);
                l->calls.push_back("append_terminated");
                s.diagnostic.append(t);
            };
            std::uint8_t w = 0u;
            c.vertex_shader_version = 0x00000300u; // unsigned < 0xfffe0300u -> warn 1
            assert(!check_minimum_caps(c, &w, hooks));
            assert(w == 1u);
            assert(c.diagnostic ==
                   std::string("Graphics card does not meet minimum system requirements.\n\n") +
                   expected_reason);
            if (expect_terminated) {
                assert((log.calls == std::vector<std::string>{"assign_terminated", "append_terminated"}));
            } else {
                assert((log.calls == std::vector<std::string>{"assign_range", "append_range"}));
                assert((log.counts == std::vector<std::uint32_t>{58u, expected_len}));
            }
        };

        DeviceCapsState base{};
        base.pixel_shader_version = 0xffff0300u;
        base.texture_caps = 0u;
        base.max_texture_width = 4096u;
        base.max_texture_height = 4096u;
        base.simultaneous_render_targets = 3u;

        { auto c = base; c.pixel_shader_version = 0xffff02ffu;
          check_fail(c, "Pixel Shader v3.0 is required.", 30u, false); }
        { auto c = base; c.texture_caps = 2u;
          check_fail(c, "NP2 texture support is required.", 32u, false); }
        { auto c = base; c.texture_caps = 0x20u;
          check_fail(c, "Non-square texture support is required.", 39u, false); }
        { auto c = base; c.max_texture_width = 4095u;
          check_fail(c, "4096x4096 textures required", 27u, false); }
        { auto c = base; c.max_texture_height = 2048u;
          check_fail(c, "4096x4096 textures required", 27u, false); }
        { auto c = base; c.simultaneous_render_targets = 2u;
          check_fail(c, "At least 3 simultaneous render targers are required.", 52u, true); }
    }

    // 27. source-46: apply_window_frame_offset
    {
        struct FrameMock {
            std::uint32_t module_handle = 0x1234u;
            bool provide_query = true;
            std::int32_t query_status = 0;
            WindowRect win_rect{0, 100, 800, 600};
            WindowRect frame_rect{0, 93, 800, 600};
            std::vector<std::string> ops;
        };
        auto dwm_query = [](std::uint32_t hwnd, std::uint32_t attr, void* out,
                            std::uint32_t size, void* ud) -> std::int32_t {
            auto* m = static_cast<FrameMock*>(ud);
            assert(attr == kDwmwaExtendedFrameBounds && size == 16u);
            m->ops.push_back("query:" + std::to_string(hwnd));
            *static_cast<WindowRect*>(out) = m->frame_rect;
            return m->query_status;
        };
        FrameMock fm{};
        WindowFrameHooks fhooks{};
        fhooks.user_data = &fm;
        fhooks.load_library = [](const char* name, void* ud) -> std::uint32_t {
            assert(std::strcmp(name, "dwmapi.dll") == 0);
            auto* m = static_cast<FrameMock*>(ud);
            m->ops.push_back("load");
            return m->module_handle;
        };
        fhooks.get_proc_address = [](std::uint32_t mod, const char* proc, void* ud) -> WindowFrameQueryFn {
            assert(std::strcmp(proc, "DwmGetWindowAttribute") == 0);
            auto* m = static_cast<FrameMock*>(ud);
            assert(mod == m->module_handle);
            m->ops.push_back("lookup");
            return m->provide_query ? WindowFrameQueryFn([](std::uint32_t h, std::uint32_t a, void* o,
                                                            std::uint32_t s, void* u) -> std::int32_t {
                auto* mm = static_cast<FrameMock*>(u);
                assert(a == 9u && s == 16u);
                mm->ops.push_back("query:" + std::to_string(h));
                *static_cast<WindowRect*>(o) = mm->frame_rect;
                return mm->query_status;
            }) : nullptr;
        };
        (void)dwm_query;
        fhooks.free_library = [](std::uint32_t mod, void* ud) -> std::int32_t {
            auto* m = static_cast<FrameMock*>(ud);
            assert(mod == m->module_handle);
            m->ops.push_back("free");
            return 1;
        };
        fhooks.get_window_rect = [](std::uint32_t hwnd, WindowRect* out, void* ud) -> std::int32_t {
            auto* m = static_cast<FrameMock*>(ud);
            m->ops.push_back("rect:" + std::to_string(hwnd));
            *out = m->win_rect;
            return 0; // Ignored BOOL
        };

        // Positive delta 100 - 93 = +7 adds to vertical_offset.
        WindowState ws{};
        ws.secondary_window = 0x55u;
        ws.vertical_offset = 40u;
        apply_window_frame_offset(ws, fhooks);
        assert(ws.vertical_offset == 47u);
        assert((fm.ops == std::vector<std::string>{"load", "lookup", "rect:85", "query:85", "free"}));

        // Negative delta (win.top < frame.top) or negative HRESULT leaves vertical_offset unchanged.
        fm.ops.clear();
        fm.win_rect.top = 90;
        fm.frame_rect.top = 100;
        apply_window_frame_offset(ws, fhooks);
        assert(ws.vertical_offset == 47u);

        fm.ops.clear();
        fm.win_rect.top = 120;
        fm.frame_rect.top = 100;
        fm.query_status = -1;
        apply_window_frame_offset(ws, fhooks);
        assert(ws.vertical_offset == 47u);

        // Wrapped signed-positive delta: win.top = INT32_MIN, frame.top = INT32_MAX -> delta = 1!
        fm.ops.clear();
        fm.query_status = 1; // S_FALSE >= 0 succeeds
        fm.win_rect.top = std::numeric_limits<std::int32_t>::min();
        fm.frame_rect.top = std::numeric_limits<std::int32_t>::max();
        apply_window_frame_offset(ws, fhooks);
        assert(ws.vertical_offset == 48u);

        // Missing proc still frees loaded module; failed load does not free.
        fm.ops.clear();
        fm.provide_query = false;
        apply_window_frame_offset(ws, fhooks);
        assert((fm.ops == std::vector<std::string>{"load", "lookup", "free"}));

        fm.ops.clear();
        fm.module_handle = 0u;
        apply_window_frame_offset(ws, fhooks);
        assert((fm.ops == std::vector<std::string>{"load"}));
    }

    // 28. source-166: update_secondary_window (create + linked frame, update, destroy)
    {
        struct WinMock {
            WindowRect parent_rect{100, 50, 900, 650}; // width=800, height=600
            std::int32_t adjust_pad = 10;
            std::uint32_t created_hwnd = 0x777u;
            std::vector<std::string> ops;
            std::uint32_t last_style = 0;
            std::uint32_t last_x = 0, last_y = 0, last_cx = 0, last_cy = 0, last_flags = 0;
            std::uint32_t last_pos_hwnd = 0;
            std::int32_t last_show = 0;
        } wm{};

        SecondaryWindowHooks shooks{};
        shooks.user_data = &wm;
        shooks.destroy_window = [](std::uint32_t hwnd, void* ud) -> std::int32_t {
            static_cast<WinMock*>(ud)->ops.push_back("destroy:" + std::to_string(hwnd));
            return 1;
        };
        shooks.adjust_window_rect = [](WindowRect* r, std::uint32_t style,
                                       std::int32_t has_menu, void* ud) -> std::int32_t {
            assert(has_menu == 0);
            auto* m = static_cast<WinMock*>(ud);
            m->last_style = style;
            m->ops.push_back("adjust:" + std::to_string(style));
            r->left -= m->adjust_pad;
            r->right += m->adjust_pad;
            return 1;
        };
        shooks.get_window_rect = [](std::uint32_t hwnd, WindowRect* out, void* ud) -> std::int32_t {
            auto* m = static_cast<WinMock*>(ud);
            m->ops.push_back("rect:" + std::to_string(hwnd));
            *out = m->parent_rect;
            return 1;
        };
        shooks.create_window = [](std::uint32_t ex, const char16_t* cls, const char16_t* title,
                                  std::uint32_t style, std::uint32_t x, std::uint32_t y,
                                  std::uint32_t w, std::uint32_t h, std::uint32_t parent,
                                  std::uint32_t menu, std::uint32_t inst, void* param,
                                  void* ud) -> std::uint32_t {
            assert(ex == 0u && parent == 0u && menu == 0u && inst == 0xabcdu && param != nullptr);
            assert(std::u16string(cls) == u"Octane5WindowClass");
            assert(std::u16string(title) == u"Second screen lol");
            auto* m = static_cast<WinMock*>(ud);
            m->ops.push_back("create:" + std::to_string(style) + ":" + std::to_string(x) + "," +
                             std::to_string(y) + ":" + std::to_string(w) + "x" + std::to_string(h));
            return m->created_hwnd;
        };
        shooks.apply_frame = [](WindowState& w, void* ud) {
            static_cast<WinMock*>(ud)->ops.push_back("frame");
            w.vertical_offset += 8u; // Verify reload before set_window_pos!
        };
        shooks.set_window_pos = [](std::uint32_t hwnd, std::uint32_t after, std::uint32_t x,
                                   std::uint32_t y, std::uint32_t cx, std::uint32_t cy,
                                   std::uint32_t flags, void* ud) -> std::int32_t {
            assert(after == 0xfffffffeu);
            auto* m = static_cast<WinMock*>(ud);
            m->last_pos_hwnd = hwnd;
            m->last_x = x; m->last_y = y; m->last_cx = cx; m->last_cy = cy; m->last_flags = flags;
            m->ops.push_back("pos:" + std::to_string(flags));
            return 1;
        };
        shooks.show_window = [](std::uint32_t hwnd, std::int32_t cmd, void* ud) -> std::int32_t {
            auto* m = static_cast<WinMock*>(ud);
            m->last_show = cmd;
            m->ops.push_back("show:" + std::to_string(hwnd));
            return 1;
        };
        shooks.set_window_long = [](std::uint32_t hwnd, std::int32_t idx,
                                    std::uint32_t style, void* ud) -> std::int32_t {
            assert(idx == -16);
            auto* m = static_cast<WinMock*>(ud);
            m->last_style = style;
            m->ops.push_back("style:" + std::to_string(hwnd));
            return 0;
        };

        // Create secondary window (odd negative gap: parent_w=800, outer_w=821 -> gap=-21 -> -21/2 = -10).
        WindowState win{};
        win.instance = 0xabcdu;
        win.primary_window = 0x111u;
        update_secondary_window(win, 801u, 400u, 0u, shooks);
        assert(win.secondary_window == 0x777u);
        assert(win.horizontal_offset == static_cast<std::uint32_t>(-10));
        assert(win.vertical_offset == 608u); // 600 + 8 from apply_frame
        assert(wm.last_pos_hwnd == 0x777u);
        assert(wm.last_x == 90u && wm.last_y == 658u && wm.last_cx == 0u && wm.last_cy == 0u &&
               wm.last_flags == 5u && wm.last_show == 5);

        // Update existing window in popup mode vs bordered mode.
        wm.ops.clear();
        update_secondary_window(win, 640u, 480u, 1u, shooks);
        assert(wm.last_style == kWindowStylePopup);
        assert(wm.last_x == 0u && wm.last_y == 0u && wm.last_cx == 660u && wm.last_cy == 480u &&
               wm.last_flags == 0x62u);

        wm.ops.clear();
        update_secondary_window(win, 640u, 480u, 0u, shooks);
        assert(wm.last_style == kWindowStyleBordered);
        assert(wm.last_x == 0x80000000u && wm.last_y == 0x80000000u && wm.last_flags == 0x60u);

        // Zero width/height destroys existing secondary window and clears handle.
        wm.ops.clear();
        update_secondary_window(win, 0u, 480u, 0u, shooks);
        assert(win.secondary_window == 0u);
        assert((wm.ops == std::vector<std::string>{"destroy:1911"}));
    }

    // 29 & 30. source-63 (allocate_scratch_buffer) & source-298 (release_scratch_buffer)
    {
        MockGraphicsDevice g_old{}, g_new{};
        init_mock_graphics(g_old, 1);
        init_mock_graphics(g_new, 2);
        std::vector<int> rel_log;
        MockResource vb_old, ib_old, vb_new, ib_new;
        init_mock_resource(vb_old, 10, &rel_log);
        init_mock_resource(ib_old, 11, &rel_log);
        init_mock_resource(vb_new, 20, &rel_log);
        init_mock_resource(ib_new, 21, &rel_log);
        g_new.vb_out = &vb_new.base;
        g_new.ib_out = &ib_new.base;

        // First-call failure preserves device & tail.
        ScratchBuffer sb{&g_old.base, &vb_old.base, &ib_old.base, 1u, 2u, 3u, 4u};
        g_new.create_vb_hr = -5;
        assert(allocate_scratch_buffer(sb, &g_new.base, 1u, 1024u, 64u) == -5);
        assert(sb.device == &g_old.base && sb.vertex_cursor == 1u && sb.index_count == 4u);
        assert(g_new.last_vb_usage == kBufferUsageDynamic);

        // Second-call failure releases vb_new (with slot still populated during release!) then nulls it.
        init_mock_graphics(g_new, 2);
        g_new.vb_out = &vb_new.base;
        g_new.ib_out = &ib_new.base;
        g_new.create_vb_hr = 1; // S_FALSE succeeds
        g_new.create_ib_hr = -7;
        bool saw_vb_populated = false;
        struct VbRelCtx { ScratchBuffer* sb; bool* flag; } vctx{&sb, &saw_vb_populated};
        vb_new.hook_ctx = &vctx;
        vb_new.on_release = [](MockResource* self) {
            auto* c = static_cast<VbRelCtx*>(self->hook_ctx);
            *c->flag = (c->sb->vertex_buffer == &self->base);
        };
        assert(allocate_scratch_buffer(sb, &g_new.base, 0u, 2048u, 0x40000001u) == -7);
        assert(saw_vb_populated);
        assert(sb.vertex_buffer == nullptr && sb.device == &g_old.base);
        assert(g_new.last_vb_usage == kBufferUsageStatic && g_new.last_ib_usage == kBufferUsageStatic);
        assert(g_new.last_ib_bytes == 4u && g_new.last_ib_format == kFormatIndex32); // (0x40000001 << 2) wraps to 4!

        // Full success: device written BEFORE add_ref, sizes/cursors written AFTER add_ref, returns 0 even on S_FALSE.
        init_mock_graphics(g_new, 2);
        vb_new.on_release = nullptr;
        g_new.vb_out = &vb_new.base;
        g_new.ib_out = &ib_new.base;
        g_new.create_vb_hr = 1;
        g_new.create_ib_hr = std::numeric_limits<std::int32_t>::max();
        bool add_ref_saw_dev_and_old_tail = false;
        struct AddRefCtx { ScratchBuffer* sb; GraphicsDevice* dev; bool* ok; } actx{&sb, &g_new.base, &add_ref_saw_dev_and_old_tail};
        g_new.hook_ctx = &actx;
        g_new.on_step = [](MockGraphicsDevice* dev, const char* op, std::uint32_t) {
            if (std::strcmp(op, "dev_add_ref") == 0) {
                auto* c = static_cast<AddRefCtx*>(dev->hook_ctx);
                *c->ok = (c->sb->device == c->dev && c->sb->vertex_cursor == 1u && c->sb->index_count == 4u);
            }
        };
        assert(allocate_scratch_buffer(sb, &g_new.base, 1u, 0x1000000u, 0x60000u) == 0);
        assert(add_ref_saw_dev_and_old_tail);
        assert(sb.device == &g_new.base && sb.vertex_buffer == &vb_new.base && sb.index_buffer == &ib_new.base);
        assert(sb.vertex_cursor == 0u && sb.index_cursor == 0u &&
               sb.vertex_bytes == 0x1000000u && sb.index_count == 0x60000u);

        // release_scratch_buffer: reverse order (IB -> VB -> device) with load-before-clear mutation & zeroing.
        rel_log.clear();
        g_new.on_step = nullptr;
        g_new.ops.clear();
        struct BufMutCtx {
            ScratchBuffer* sb;
            ComResource* alt_vb;
            bool saw_ib_present = false;
        } bmctx{&sb, &vb_old.base};
        ib_new.hook_ctx = &bmctx;
        ib_new.on_release = [](MockResource* self) {
            auto* c = static_cast<BufMutCtx*>(self->hook_ctx);
            c->saw_ib_present = (c->sb->index_buffer == &self->base);
            c->sb->vertex_buffer = c->alt_vb; // Must be released next!
        };
        sb.vertex_cursor = 77u;
        sb.index_cursor = 88u;
        release_scratch_buffer(sb);
        assert(bmctx.saw_ib_present);
        assert((rel_log == std::vector<int>{21, 10})); // ib_new, then mutated vb_old (not vb_new!)
        assert(g_new.release_calls == 1);
        assert(sb.device == nullptr && sb.vertex_buffer == nullptr && sb.index_buffer == nullptr);
        assert(sb.vertex_cursor == 0u && sb.index_cursor == 0u &&
               sb.vertex_bytes == 0u && sb.index_count == 0u);
        // Repeated release is idempotent.
        release_scratch_buffer(sb);
        assert(g_new.release_calls == 1);
    }

    // 31 & 32. source-294 (release_graphics_entry) & source-293 (release_all_graphics_entries)
    {
        struct TestGraphicBlock {
            GraphicsReferenceBase early{};
            std::uint32_t guard = 0xdeadbeefu;
            GraphicsResourcePrefix prefix{};
            GraphicsReferenceBase late{};
        };
        struct DestroyCtx {
            GraphicsEntry* entry = nullptr;
            int calls = 0;
            std::uint32_t last_flags = 0;
            bool saw_resource_present = false;
            bool overwrite_resource = false;
            GraphicsResourcePrefix* replacement = nullptr;
        };
        auto destroy_cb = [](GraphicsReferenceBase* base, std::uint32_t flags) -> void* {
            auto* c = static_cast<DestroyCtx*>(base->user_data);
            ++c->calls;
            c->last_flags = flags;
            c->saw_resource_present = (c->entry != nullptr && c->entry->resource != nullptr);
            if (c->overwrite_resource && c->entry != nullptr) {
                c->entry->resource = c->replacement;
            }
            return base;
        };
        const GraphicsReferenceVtable ref_vt{destroy_cb};

        auto make_offsets = [](TestGraphicBlock& blk, bool negative, std::ptrdiff_t (&offs)[2]) {
            auto* vbptr = reinterpret_cast<char*>(&blk.prefix.virtual_base_offsets);
            auto* target = reinterpret_cast<char*>(negative ? &blk.early : &blk.late);
            offs[0] = 0;
            offs[1] = target - vbptr;
        };

        // Null resource returns true immediately.
        {
            GraphicsEntry e{1u, 0x99u, nullptr};
            assert(release_graphics_entry(e, false));
            assert(e.ownership == 1u && e.unknown == 0x99u);
        }

        // Owned + !force leaves entry and count untouched, returns false.
        {
            TestGraphicBlock blk{};
            std::ptrdiff_t offs[2]{};
            make_offsets(blk, false, offs);
            blk.prefix.virtual_base_offsets = offs;
            blk.late.vtable = &ref_vt;
            blk.late.references = 1u;
            DestroyCtx dctx{};
            blk.late.user_data = &dctx;
            GraphicsEntry e{5u, 0x1234u, &blk.prefix};
            dctx.entry = &e;
            assert(!release_graphics_entry(e, false));
            assert(e.resource == &blk.prefix && blk.late.references == 1u && dctx.calls == 0);
        }

        // Force release with count == 0 underflows unsigned to 0xffffffffu, does not call destroy, clears resource.
        {
            TestGraphicBlock blk{};
            std::ptrdiff_t offs[2]{};
            make_offsets(blk, true, offs);
            blk.prefix.virtual_base_offsets = offs;
            blk.early.vtable = &ref_vt;
            blk.early.references = 0u;
            DestroyCtx dctx{};
            blk.early.user_data = &dctx;
            GraphicsEntry e{1u, 0u, &blk.prefix};
            dctx.entry = &e;
            assert(release_graphics_entry(e, true));
            assert(e.resource == nullptr && blk.early.references == 0xffffffffu && dctx.calls == 0);
        }

        // Force release drains count 5 -> 0 using negative displacement, calls destroy(1), overwrites replacement.
        {
            TestGraphicBlock blk{};
            std::ptrdiff_t offs[2]{};
            make_offsets(blk, true, offs);
            blk.prefix.virtual_base_offsets = offs;
            blk.early.vtable = &ref_vt;
            blk.early.references = 5u;
            DestroyCtx dctx{};
            dctx.overwrite_resource = true;
            dctx.replacement = &blk.prefix;
            blk.early.user_data = &dctx;
            GraphicsEntry e{3u, 0xfeedbeefu, &blk.prefix};
            dctx.entry = &e;
            assert(release_graphics_entry(e, true));
            assert(dctx.calls == 1 && dctx.last_flags == 1u && dctx.saw_resource_present);
            assert(blk.early.references == 0u && e.resource == nullptr);
            assert(e.ownership == 3u && e.unknown == 0xfeedbeefu);
        }

        // Ordinary release on high-bit count (0x80000000u) decrements once without destroy and clears resource.
        {
            TestGraphicBlock blk{};
            std::ptrdiff_t offs[2]{};
            make_offsets(blk, false, offs);
            blk.prefix.virtual_base_offsets = offs;
            blk.late.vtable = &ref_vt;
            blk.late.references = 0x80000000u;
            DestroyCtx dctx{};
            blk.late.user_data = &dctx;
            GraphicsEntry e{0u, 0u, &blk.prefix};
            dctx.entry = &e;
            assert(release_graphics_entry(e, false));
            assert(blk.late.references == 0x7fffffffu && dctx.calls == 0 && e.resource == nullptr);
        }

        // source-293: release_all_graphics_entries (sub-entry distance, relocation, and out-of-range shrink)
        {
            // Sub-entry byte distance truncates to 0 and touches nothing.
            GraphicsEntry backing[2]{};
            GraphicsEntryTable sub_tbl{
                backing,
                reinterpret_cast<GraphicsEntry*>(reinterpret_cast<char*>(backing) + sizeof(GraphicsEntry) - 1),
                backing + 2
            };
            bool err_called = false;
            GraphicsEntryReleaseHooks sub_hooks{};
            sub_hooks.user_data = &err_called;
            sub_hooks.range_error = [](void* ud) { *static_cast<bool*>(ud) = true; };
            release_all_graphics_entries(sub_tbl, 0u, sub_hooks);
            assert(!err_called);

            // Full forced release across 3 entries with mid-loop table relocation.
            TestGraphicBlock blks[3]{};
            std::ptrdiff_t offs[3][2]{};
            DestroyCtx dctxs[3]{};
            GraphicsEntry arr_a[3]{};
            GraphicsEntry arr_b[4]{};
            GraphicsEntryTable tbl{arr_a, arr_a + 3, arr_a + 3};

            struct RelocCtx {
                GraphicsEntryTable* tbl;
                GraphicsEntry* arr_b;
                std::vector<int> order;
            } rctx{&tbl, arr_b, {}};

            for (int i = 0; i < 3; ++i) {
                make_offsets(blks[i], (i % 2) == 1, offs[i]);
                blks[i].prefix.virtual_base_offsets = offs[i];
                auto& ref = ((i % 2) == 1) ? blks[i].early : blks[i].late;
                ref.vtable = &ref_vt;
                ref.references = static_cast<std::uint32_t>(i + 1);
                dctxs[i].entry = &arr_b[i];
                ref.user_data = &dctxs[i];
                arr_a[i] = {static_cast<std::uint32_t>(i), 0u, &blks[i].prefix};
                arr_b[i] = arr_a[i];
            }

            GraphicsEntryReleaseHooks rhooks{};
            rhooks.user_data = &rctx;
            rhooks.release_entry = [](GraphicsEntry& e, bool force, void* ud) -> bool {
                assert(force);
                auto* c = static_cast<RelocCtx*>(ud);
                c->order.push_back(static_cast<int>(e.ownership));
                bool res = release_graphics_entry(e, force);
                if (e.ownership == 0u) {
                    // Relocate table storage after first entry!
                    c->tbl->begin = c->arr_b;
                    c->tbl->end = c->arr_b + 4;
                    c->tbl->capacity = c->arr_b + 4;
                }
                return res;
            };
            release_all_graphics_entries(tbl, 99u, rhooks);
            // Snapshotted count=3 must still run exactly 3 times, reading indices 1 & 2 from relocated arr_b!
            assert((rctx.order == std::vector<int>{0, 1, 2}));
            assert(arr_a[0].resource == nullptr && arr_a[1].resource != nullptr);
            assert(arr_b[1].resource == nullptr && arr_b[2].resource == nullptr);
            assert(dctxs[0].calls == 1 && dctxs[1].calls == 1 && dctxs[2].calls == 1);

            // Shrinking table below next index triggers range_error hook.
            GraphicsEntry shrink_arr[3]{};
            GraphicsEntryTable stbl{shrink_arr, shrink_arr + 3, shrink_arr + 3};
            struct ShrinkCtx {
                GraphicsEntryTable* tbl;
                int released = 0;
                int range_errors = 0;
            } sctx{&stbl};
            GraphicsEntryReleaseHooks shooks{};
            shooks.user_data = &sctx;
            shooks.release_entry = [](GraphicsEntry&, bool, void* ud) -> bool {
                auto* c = static_cast<ShrinkCtx*>(ud);
                ++c->released;
                c->tbl->end = c->tbl->begin + 1; // Shrink so index 1 is out of range!
                return true;
            };
            shooks.range_error = [](void* ud) {
                ++static_cast<ShrinkCtx*>(ud)->range_errors;
            };
            release_all_graphics_entries(stbl, 0u, shooks);
            assert(sctx.released == 1 && sctx.range_errors == 1);
        }
    }

    // 33. source-452: construct_record48_zero_copy (overlap, self-alias, unaligned input)
    {
        auto run_model = [](std::uint8_t* buf, unsigned dst, unsigned src) {
            for (unsigned i = 0; i < 48u; ++i) {
                buf[dst + i] = 0u;
            }
            for (unsigned block = 0; block < 48u; block += 16u) {
                std::uint8_t tmp[16];
                std::memcpy(tmp, buf + src + block, 16u);
                std::memcpy(buf + dst + block, tmp, 16u);
            }
        };

        unsigned cases = 0;
        for (unsigned pattern = 0; pattern < 4u; ++pattern) {
            for (unsigned dst = 96u; dst <= 108u; dst += 4u) {
                for (unsigned src = 16u; src <= 192u; ++src) {
                    alignas(16) std::uint8_t actual[256];
                    std::uint8_t expected[256];
                    for (unsigned i = 0; i < 256u; ++i) {
                        unsigned v = (i * 73u + pattern * 29u) ^ (i >> (pattern % 5u));
                        if (pattern == 0u) v = 0u;
                        if (pattern == 1u) v = 255u;
                        actual[i] = expected[i] = static_cast<std::uint8_t>(v);
                    }
                    run_model(expected, dst, src);
                    auto* target = reinterpret_cast<Record48*>(actual + dst);
                    Record48* res = construct_record48_zero_copy(*target, actual + src);
                    assert(res == target);
                    assert(std::memcmp(actual, expected, sizeof(actual)) == 0);
                    ++cases;
                }
            }
        }
        assert(cases == 4u * 4u * 177u);
    }

    // 34. source-2160: copy_graphics_slot16_range (disjoint, overlap, null dst skip)
    {
        auto fill_buf = [](std::uint8_t* p, std::size_t n, unsigned seed) {
            for (std::size_t i = 0; i < n; ++i) {
                p[i] = static_cast<std::uint8_t>(i * 37u + seed);
            }
        };
        auto model_slot16 = [](std::uint8_t* buf, unsigned src, unsigned count, unsigned dst) {
            for (unsigned c = 0; c < count; ++c) {
                std::uint8_t tmp[16];
                std::memcpy(tmp, buf + src + c * 16u, 16u);
                std::memcpy(buf + dst + c * 16u, tmp, 16u);
            }
        };

        std::uint8_t src_buf[128], dst_buf[256], exp_buf[256];
        for (unsigned n = 0; n <= 7u; ++n) {
            fill_buf(src_buf, sizeof(src_buf), 19u);
            fill_buf(dst_buf, sizeof(dst_buf), 73u);
            fill_buf(exp_buf, sizeof(exp_buf), 73u);
            std::uintptr_t end_addr =
                copy_graphics_slot16_range(src_buf + 3, src_buf + 3 + n * 16u, dst_buf + 5);
            assert(end_addr == reinterpret_cast<std::uintptr_t>(dst_buf + 5 + n * 16u));
            std::memcpy(exp_buf + 5, src_buf + 3, n * 16u);
            assert(std::memcmp(dst_buf, exp_buf, sizeof(dst_buf)) == 0);

            for (unsigned delta = 0; delta <= 25u; ++delta) {
                fill_buf(dst_buf, sizeof(dst_buf), 41u);
                fill_buf(exp_buf, sizeof(exp_buf), 41u);
                model_slot16(exp_buf, 48u, n, 48u + delta);
                std::uintptr_t r1 = copy_graphics_slot16_range(
                    dst_buf + 48u, dst_buf + 48u + n * 16u, dst_buf + 48u + delta);
                assert(r1 == reinterpret_cast<std::uintptr_t>(dst_buf + 48u + delta + n * 16u));
                assert(std::memcmp(dst_buf, exp_buf, sizeof(dst_buf)) == 0);

                if (delta > 0u) {
                    fill_buf(dst_buf, sizeof(dst_buf), 41u);
                    fill_buf(exp_buf, sizeof(exp_buf), 41u);
                    model_slot16(exp_buf, 48u, n, 48u - delta);
                    std::uintptr_t r2 = copy_graphics_slot16_range(
                        dst_buf + 48u, dst_buf + 48u + n * 16u, dst_buf + 48u - delta);
                    assert(r2 == reinterpret_cast<std::uintptr_t>(dst_buf + 48u - delta + n * 16u));
                    assert(std::memcmp(dst_buf, exp_buf, sizeof(dst_buf)) == 0);
                }
            }
        }
        // Empty and null destination single-step skip (must not dereference source).
        assert(copy_graphics_slot16_range(nullptr, nullptr, nullptr) == 0u);
        const void* unmapped = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x1000u));
        const void* unmapped_end = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(0x1010u));
        assert(copy_graphics_slot16_range(unmapped, unmapped_end, nullptr) == 16u);
    }

    // 35. source-2161: copy_graphics_record68_range (zero-then-copy member, overlap, null skip)
    {
        auto model_rec68 = [](std::uint8_t* buf, unsigned src, unsigned count, unsigned dst) {
            for (unsigned c = 0; c < count; ++c) {
                unsigned s = src + c * 68u;
                unsigned d = dst + c * 68u;
                std::uint8_t w[4];
                std::memcpy(w, buf + s, 4u);
                std::memcpy(buf + d, w, 4u);
                std::memset(buf + d + 4u, 0, 48u);
                for (unsigned blk = 0; blk < 48u; blk += 16u) {
                    std::uint8_t tmp[16];
                    std::memcpy(tmp, buf + s + 4u + blk, 16u);
                    std::memcpy(buf + d + 4u + blk, tmp, 16u);
                }
                for (unsigned off = 52u; off < 68u; off += 4u) {
                    std::memcpy(w, buf + s + off, 4u);
                    std::memcpy(buf + d + off, w, 4u);
                }
            }
        };

        alignas(16) std::uint8_t actual[768], expected[768];
        for (unsigned count = 0; count < 4u; ++count) {
            for (unsigned dst = 16u; dst <= 480u; dst += 4u) {
                for (unsigned i = 0; i < sizeof(actual); ++i) {
                    actual[i] = expected[i] = static_cast<std::uint8_t>((i * 73u + count * 31u) ^ (i >> 2u));
                }
                model_rec68(expected, 256u, count, dst);
                auto* a = reinterpret_cast<GraphicsRecord68*>(actual + 256u);
                auto* d = reinterpret_cast<GraphicsRecord68*>(actual + dst);
                GraphicsRecord68* r = copy_graphics_record68_range(a, a + count, d);
                assert(r == d + count);
                assert(std::memcmp(actual, expected, sizeof(actual)) == 0);
            }
        }
        // Single-element null destination skips without dereference and advances by 68.
        auto* a = reinterpret_cast<GraphicsRecord68*>(actual + 256u);
        assert(reinterpret_cast<std::uintptr_t>(copy_graphics_record68_range(a, a + 1, nullptr)) == 68u);
        assert(copy_graphics_record68_range(a, a, nullptr) == nullptr);
    }

    // 36. source-2163: allocate_graphics_slot16_vector & allocate_graphics_record68_vector
    {
        struct VecAllocEnv {
            std::uint8_t arena[2048]{};
            std::uint8_t* next_alloc = nullptr;
            unsigned calls_new = 0;
            unsigned calls_delete = 0;
            unsigned calls_fail = 0;
            std::uint32_t last_bytes = 0;
            void* last_deleted = nullptr;
        } env{};

        GraphicsVectorHooks hooks{};
        hooks.user_data = &env;
        hooks.allocate = [](std::uint32_t bytes, void* ud) -> void* {
            auto* e = static_cast<VecAllocEnv*>(ud);
            ++e->calls_new;
            e->last_bytes = bytes;
            return e->next_alloc;
        };
        hooks.deallocate = [](void* ptr, void* ud) {
            auto* e = static_cast<VecAllocEnv*>(ud);
            ++e->calls_delete;
            e->last_deleted = ptr;
        };
        hooks.on_allocation_failure = [](void* ud) {
            ++static_cast<VecAllocEnv*>(ud)->calls_fail;
        };

        auto reset_env = [&]() {
            env.calls_new = env.calls_delete = env.calls_fail = 0;
            env.last_bytes = 0;
            env.last_deleted = nullptr;
            for (std::size_t i = 0; i < sizeof(env.arena); ++i) {
                env.arena[i] = static_cast<std::uint8_t>((i * 37u + 91u) ^ (i >> 3u));
            }
        };

        // 16-byte vector normal reallocation + byte-overlap + overflow/failure/zero cases.
        reset_env();
        env.next_alloc = env.arena + 1100u;
        GraphicsSlot16Vector v16{env.arena + 256u, env.arena + 256u + 3u * 16u, env.arena + 256u + 900u};
        std::uint8_t orig_slots[48];
        std::memcpy(orig_slots, v16.begin, 48u);
        allocate_graphics_slot16_vector(v16, 5u, hooks);
        assert(env.calls_new == 1u && env.last_bytes == 80u);
        assert(env.calls_delete == 1u && env.last_deleted == env.arena + 256u);
        assert(env.calls_fail == 0u);
        assert(v16.begin == env.arena + 1100u);
        assert(v16.end == env.arena + 1100u + 48u);
        assert(v16.capacity_end == env.arena + 1100u + 80u);
        assert(std::memcmp(v16.begin, orig_slots, 48u) == 0);

        // Overflow count (> 0x0fffffffu) skips allocate and invokes on_allocation_failure.
        reset_env();
        env.next_alloc = nullptr;
        GraphicsSlot16Vector v16_ovf{};
        allocate_graphics_slot16_vector(v16_ovf, 0x10000000u, hooks);
        assert(env.calls_new == 0u && env.calls_fail == 1u && env.calls_delete == 0u);
        assert(v16_ovf.begin == nullptr && v16_ovf.end == nullptr && v16_ovf.capacity_end == nullptr);

        // Max valid count (0x0fffffffu) calls allocate with 0xfffffff0u bytes.
        reset_env();
        env.next_alloc = env.arena + 1100u;
        GraphicsSlot16Vector v16_max{};
        allocate_graphics_slot16_vector(v16_max, 0x0fffffffu, hooks);
        assert(env.calls_new == 1u && env.last_bytes == 0xfffffff0u && env.calls_fail == 0u);

        // Count == 0 with existing single slot deletes old, skips copy, sets begin=null, end=16.
        reset_env();
        env.next_alloc = nullptr;
        GraphicsSlot16Vector v16_zero{env.arena + 256u, env.arena + 256u + 16u, env.arena + 256u + 64u};
        allocate_graphics_slot16_vector(v16_zero, 0u, hooks);
        assert(env.calls_new == 0u && env.calls_fail == 0u && env.calls_delete == 1u);
        assert(v16_zero.begin == nullptr && v16_zero.capacity_end == nullptr);
        assert(reinterpret_cast<std::uintptr_t>(v16_zero.end) == 16u);

        // 68-byte record vector normal allocation + overlap + overflow + zero count.
        reset_env();
        env.next_alloc = env.arena + 1100u;
        GraphicsRecord68Vector v68{env.arena + 256u, env.arena + 256u + 2u * 68u, env.arena + 256u + 900u};
        std::uint8_t orig_recs[136];
        std::memcpy(orig_recs, v68.begin, 136u);
        allocate_graphics_record68_vector(v68, 4u, hooks);
        assert(env.calls_new == 1u && env.last_bytes == 272u);
        assert(env.calls_delete == 1u && env.last_deleted == env.arena + 256u);
        assert(env.calls_fail == 0u);
        assert(v68.begin == env.arena + 1100u);
        assert(v68.end == env.arena + 1100u + 136u);
        assert(v68.capacity_end == env.arena + 1100u + 272u);
        assert(std::memcmp(v68.begin, orig_recs, 136u) == 0);

        // Overflow count (> 0x03c3c3c3u) skips allocate and invokes on_allocation_failure.
        reset_env();
        env.next_alloc = nullptr;
        GraphicsRecord68Vector v68_ovf{};
        allocate_graphics_record68_vector(v68_ovf, 0x03c3c3c4u, hooks);
        assert(env.calls_new == 0u && env.calls_fail == 1u && env.calls_delete == 0u);

        // Self-overlap relocation (dst == src) zeroes each 48-byte member then copies zeroed bytes.
        reset_env();
        env.next_alloc = env.arena + 512u;
        GraphicsRecord68Vector v68_self{env.arena + 512u, env.arena + 512u + 68u, env.arena + 512u + 68u};
        std::uint8_t head_bytes[4], tail_bytes[16];
        std::memcpy(head_bytes, env.arena + 512u, 4u);
        std::memcpy(tail_bytes, env.arena + 512u + 52u, 16u);
        allocate_graphics_record68_vector(v68_self, 1u, hooks);
        assert(std::memcmp(env.arena + 512u, head_bytes, 4u) == 0);
        for (unsigned i = 4u; i < 52u; ++i) {
            assert(env.arena[512u + i] == 0u);
        }
        assert(std::memcmp(env.arena + 512u + 52u, tail_bytes, 16u) == 0);
    }

    // 37. source-245: pump_window_messages (counts, WM_QUIT, mutation, IAT caching)
    {
        struct PumpEnv {
            MessagePumpHooks* hooks = nullptr;
            unsigned count = 0;
            unsigned polls = 0;
            unsigned handled = 0;
            unsigned phase = 0;
            bool mutate = false;
            WindowMessage* active = nullptr;
            std::vector<std::uint32_t> trace;
        };

        auto tr1 = [](const WindowMessage* m, void* ud) -> std::int32_t {
            auto* e = static_cast<PumpEnv*>(ud);
            assert(e->phase == 1u && m == e->active);
            e->phase = 2u;
            e->trace.push_back(2u);
            e->trace.push_back(m->message);
            e->trace.push_back(m->wparam);
            const_cast<WindowMessage*>(m)->wparam ^= 0xffffffffu;
            return 0;
        };
        auto disp1 = [](const WindowMessage* m, void* ud) -> std::int32_t {
            auto* e = static_cast<PumpEnv*>(ud);
            assert(e->phase == 2u && m == e->active);
            e->phase = 0u;
            e->trace.push_back(4u);
            e->trace.push_back(m->message);
            e->trace.push_back(m->wparam);
            ++e->handled;
            return -123;
        };

        const unsigned counts[] = {0u, 1u, 2u, 17u};
        for (unsigned c : counts) {
            for (int mut = 0; mut < 2; ++mut) {
                PumpEnv env{};
                env.count = c;
                env.mutate = (mut != 0);
                MessagePumpHooks hooks{};
                env.hooks = &hooks;
                hooks.user_data = &env;
                hooks.translate = tr1;
                hooks.dispatch = disp1;
                hooks.peek = [](WindowMessage* m, std::uint32_t hwnd, std::uint32_t fmin,
                                std::uint32_t fmax, std::uint32_t rm, void* ud) -> std::int32_t {
                    auto* e = static_cast<PumpEnv*>(ud);
                    assert(hwnd == 0u && fmin == 0u && fmax == 0u && rm == 1u);
                    assert(e->phase == 0u);
                    e->trace.push_back(1u);
                    ++e->polls;
                    if (e->active == nullptr) e->active = m;
                    assert(e->active == m);
                    if (e->polls == 1u && e->mutate) {
                        // First peek mutates hook slots: cached peek remains unchanged,
                        // while dispatch & translate are read AFTER first nonzero poll!
                        e->hooks->peek = [](WindowMessage*, std::uint32_t, std::uint32_t,
                                            std::uint32_t, std::uint32_t, void*) -> std::int32_t {
                            assert(false);
                            return 0;
                        };
                        e->hooks->translate = [](const WindowMessage* msg, void* ud2) -> std::int32_t {
                            auto* e2 = static_cast<PumpEnv*>(ud2);
                            assert(e2->phase == 1u && msg == e2->active);
                            e2->phase = 2u;
                            e2->trace.push_back(3u);
                            e2->trace.push_back(msg->message);
                            e2->trace.push_back(msg->wparam);
                            const_cast<WindowMessage*>(msg)->wparam ^= 0xffffffffu;
                            e2->hooks->translate = nullptr;
                            e2->hooks->dispatch = nullptr;
                            return -7;
                        };
                        e->hooks->dispatch = [](const WindowMessage* msg, void* ud2) -> std::int32_t {
                            auto* e2 = static_cast<PumpEnv*>(ud2);
                            assert(e2->phase == 2u && msg == e2->active);
                            e2->phase = 0u;
                            e2->trace.push_back(5u);
                            e2->trace.push_back(msg->message);
                            e2->trace.push_back(msg->wparam);
                            ++e2->handled;
                            return -123;
                        };
                    }
                    if (e->handled == e->count) return 0;
                    m->window = 0x100u + e->handled;
                    m->message = (e->handled == 0u) ? 0x12u : (e->handled == 1u ? 0u : 0x400u + e->handled);
                    m->wparam = 0x81234567u + e->handled;
                    e->phase = 1u;
                    return (e->handled % 2u != 0u) ? -1 : 2;
                };

                pump_window_messages(hooks);
                assert(env.polls == c + 1u);
                assert(env.handled == c);
                assert(env.phase == 0u);
                if (c > 0u) {
                    // Check first message (WM_QUIT 0x12) was translated & dispatched with flipped wparam.
                    assert(env.trace[0] == 1u);
                    assert(env.trace[1] == (mut ? 3u : 2u));
                    assert(env.trace[2] == 0x12u);
                    assert(env.trace[3] == 0x81234567u);
                    assert(env.trace[4] == (mut ? 5u : 4u));
                    assert(env.trace[5] == 0x12u);
                    assert(env.trace[6] == (0x81234567u ^ 0xffffffffu));
                }
            }
        }
    }

    // 38. source-2043: update_model_viewer_transform (camera capture, 3x16 copy, 2-stage debug reload)
    {
        struct PrintEntry {
            int out_id = 0;
            int a = 0, b = 0, c = 0;
            std::string fmt;
            double x = 0.0, y = 0.0, z = 0.0;
        };
        struct ViewerEnv {
            ModelViewer* viewer = nullptr;
            ModelViewerCamera* cam1 = nullptr;
            ModelViewerCamera* cam2 = nullptr;
            ModelViewerDebugOutput* current_out = nullptr;
            ModelViewerDebugOutput* out1 = nullptr;
            ModelViewerDebugOutput* out2 = nullptr;
            unsigned mode = 0;
            unsigned update_calls = 0;
            float observed_elapsed = 0.0f;
            std::vector<PrintEntry> prints;
        };

        auto write_f32 = [](std::uint8_t* dst, std::uint32_t bits) {
            std::memcpy(dst, &bits, 4u);
        };
        const std::uint32_t finite_bits[6] = {
            0x3f800000u, 0xc0200000u, 0x3e800000u, // dir: 1.0, -2.5, 0.25
            0x80000000u, 0x41200000u, 0xc1480000u  // pos: -0.0, 10.0, -12.5
        };
        const std::uint32_t edge_bits[6] = {
            0x7f800000u, 0xff800000u, 0x7fc12345u, // +Inf, -Inf, qNaN
            0x00000001u, 0x80000000u, 0x7f7fffffu  // min subnormal, -0.0, FLT_MAX
        };

        for (unsigned mode = 0; mode < 32u; ++mode) {
            ModelViewerCamera cam1{}, cam2{};
            std::memset(cam1.matrix, 0xa5, sizeof(cam1.matrix));
            std::memset(cam2.matrix, 0x6d, sizeof(cam2.matrix));
            ModelViewerRoot root{&cam1};
            ModelViewer viewer{};
            viewer.root = &root;
            std::uint32_t ebits = (mode == 15u) ? 0x80000000u : 0x3f123456u;
            std::memcpy(&viewer.elapsed, &ebits, 4u);
            viewer.hide_diagnostics = (mode & 1u) ? 1u : 0u;

            ModelViewerDebugOutput out1{}, out2{};
            ViewerEnv env{&viewer, &cam1, &cam2, &out1, &out1, &out2, mode, 0u, 0.0f, {}};

            viewer.transform.user_data = &env;
            viewer.transform.update = [](ModelViewerTransform* t, float el, int a0, int a1, int a2, void* ud) {
                auto* e = static_cast<ViewerEnv*>(ud);
                ++e->update_calls;
                e->observed_elapsed = el;
                assert(t == &e->viewer->transform);
                assert(a0 == 1 && a1 == 0 && a2 == 0);
                // Camera must not be written before transform.update runs.
                for (std::uint8_t b : e->cam1->matrix) assert(b == 0xa5u);
                for (unsigned i = 0; i < 48u; ++i) {
                    t->matrix[i] = static_cast<std::uint8_t>(i * 11u + e->mode * 7u);
                }
                const std::uint32_t fin[6] = {
                    0x3f800000u, 0xc0200000u, 0x3e800000u,
                    0x80000000u, 0x41200000u, 0xc1480000u};
                const std::uint32_t edg[6] = {
                    0x7f800000u, 0xff800000u, 0x7fc12345u,
                    0x00000001u, 0x80000000u, 0x7f7fffffu};
                const std::uint32_t* vals = (e->mode & 16u) ? edg : fin;
                for (unsigned i = 0; i < 6u; ++i) {
                    std::memcpy(t->matrix + 0x18u + 4u * i, &vals[i], 4u);
                }
                if (e->mode & 2u) {
                    e->viewer->hide_diagnostics = (e->mode & 1u) ? 0u : 0x80u;
                }
                if (e->mode & 4u) {
                    // Swapping root->camera must NOT redirect the copy (captured earlier!).
                    e->viewer->root->camera = e->cam2;
                }
            };

            auto print_fn = [](ModelViewerDebugOutput* self, int a, int b, int c,
                               const char* fmt, double x, double y, double z, void* ud) {
                auto* e = static_cast<ViewerEnv*>(ud);
                int id = (self == e->out1) ? 1 : ((self == e->out2) ? 2 : 3);
                e->prints.push_back({id, a, b, c, fmt, x, y, z});
                if (e->prints.size() == 1u && (e->mode & 8u)) {
                    // Mutate camera dir[0] and swap debug output before second print!
                    float neg75 = -7.5f;
                    std::memcpy(e->cam1->matrix + 0x18u, &neg75, 4u);
                    e->current_out = e->out2;
                }
            };
            out1.print = print_fn;
            out1.user_data = &env;
            out2.print = print_fn;
            out2.user_data = &env;

            ModelViewerHooks mhooks{};
            mhooks.user_data = &env;
            mhooks.get_debug_output = [](void* ud) -> ModelViewerDebugOutput* {
                return static_cast<ViewerEnv*>(ud)->current_out;
            };

            update_model_viewer_transform(viewer, mhooks);
            assert(env.update_calls == 1u);
            std::uint32_t obs_bits = 0;
            std::memcpy(&obs_bits, &env.observed_elapsed, 4u);
            assert(obs_bits == ebits);

            // cam2 must stay completely untouched even when mode & 4 swapped root->camera.
            for (std::uint8_t b : cam2.matrix) assert(b == 0x6du);

            const bool hidden = (mode & 2u) ? ((mode & 1u) == 0u) : ((mode & 1u) != 0u);
            assert(env.prints.size() == (hidden ? 0u : 2u));
            if (!hidden && !(mode & 16u)) {
                assert(env.prints[0].out_id == 1);
                assert(env.prints[0].a == 2 && env.prints[0].b == 9 && env.prints[0].c == 10);
                assert(env.prints[0].fmt == "Cam Pos: %.2f %.2f %.2f");
                assert(env.prints[0].x == 0.0 && env.prints[0].y == 10.0 && env.prints[0].z == -12.5);
                assert(env.prints[1].out_id == ((mode & 8u) ? 2 : 1));
                assert(env.prints[1].a == 2 && env.prints[1].b == 10 && env.prints[1].c == 10);
                assert(env.prints[1].fmt == "Cam Dir: %.2f %.2f %.2f");
                assert(env.prints[1].x == ((mode & 8u) ? -7.5 : 1.0));
                assert(env.prints[1].y == -2.5 && env.prints[1].z == 0.25);
            }

            std::uint8_t expected_mat[48];
            for (unsigned i = 0; i < 48u; ++i) {
                expected_mat[i] = static_cast<std::uint8_t>(i * 11u + mode * 7u);
            }
            const std::uint32_t* vals = (mode & 16u) ? edge_bits : finite_bits;
            for (unsigned i = 0; i < 6u; ++i) {
                write_f32(expected_mat + 0x18u + 4u * i, vals[i]);
            }
            if (!hidden && (mode & 8u)) {
                float neg75 = -7.5f;
                std::memcpy(expected_mat + 0x18u, &neg75, 4u);
            }
            assert(std::memcmp(cam1.matrix, expected_mat, 48u) == 0);
        }
    }

    // 39. source-374: select_record24_growth_capacity (1.5x growth, max bound, wrapped distance)
    {
        // Empty vector header -> candidate 0, returns required.
        VectorHeader32 h_empty{0x1000u, 0x1000u, 0x1000u};
        assert(select_record24_growth_capacity(h_empty, 0u) == 0u);
        assert(select_record24_growth_capacity(h_empty, 5u) == 5u);

        // Normal 1.5x growth: capacity = 10 -> candidate = 15.
        VectorHeader32 h10{0x2000u, 0x2000u, 0x2000u + 10u * 24u};
        assert(select_record24_growth_capacity(h10, 12u) == 15u);
        assert(select_record24_growth_capacity(h10, 20u) == 20u);

        // Odd capacity rounds half down: capacity = 3 -> half = 1 -> candidate = 4.
        VectorHeader32 h3{0x3000u, 0x3000u, 0x3000u + 3u * 24u};
        assert(select_record24_growth_capacity(h3, 1u) == 4u);

        // Max positive signed 32-bit distance: 0x7ffffff8 / 24 = 0x05555555 -> half = 0x02aaaaaa -> 0x07ffffff.
        const std::uint32_t max_pos_cap = 0x05555555u;
        VectorHeader32 h_fit{0x00100000u, 0x00100000u, 0x00100000u + max_pos_cap * 24u};
        assert(select_record24_growth_capacity(h_fit, 1u) == 0x07ffffffu);
        assert(select_record24_growth_capacity(h_fit, 0x08000000u) == 0x08000000u);

        // Distance >= 0x80000000 wraps negative in signed 32-bit division: capacity = 0xfaaaaaab -> candidate = 0.
        VectorHeader32 h_ovf{0x00100000u, 0x00100000u, 0x00100000u + 0x80000000u};
        assert(select_record24_growth_capacity(h_ovf, 7u) == 7u);

        // Wrapped negative distance (capacity_end < begin by 48 bytes -> signed -48 / 24 = -2 -> 0xfffffffeu).
        VectorHeader32 h_neg{0x1030u, 0x1000u, 0x1000u};
        assert(select_record24_growth_capacity(h_neg, 9u) == 9u);
    }

    // 40. source-1888: allocate_record24_storage (zero, valid, max boundary, overflow, null failure)
    {
        struct AllocEnv {
            void* next_ptr = nullptr;
            std::uint32_t alloc_calls = 0;
            std::uint32_t last_bytes = 0;
            std::uint32_t fail_calls = 0;
        } env{};
        GraphicsVectorHooks hooks{};
        hooks.user_data = &env;
        hooks.allocate = [](std::uint32_t bytes, void* ud) -> void* {
            auto* e = static_cast<AllocEnv*>(ud);
            ++e->alloc_calls;
            e->last_bytes = bytes;
            return e->next_ptr;
        };
        hooks.on_allocation_failure = [](void* ud) {
            ++static_cast<AllocEnv*>(ud)->fail_calls;
        };

        // Zero count returns null without invoking allocate or on_allocation_failure.
        std::uint8_t dummy[48]{};
        env.next_ptr = dummy;
        assert(allocate_record24_storage(0u, hooks) == nullptr);
        assert(env.alloc_calls == 0u && env.fail_calls == 0u);

        // Normal allocation passes count * 24 bytes.
        assert(allocate_record24_storage(2u, hooks) == dummy);
        assert(env.alloc_calls == 1u && env.last_bytes == 48u && env.fail_calls == 0u);

        // Exact max boundary (0x0aaaaaaa) succeeds if allocator returns non-null.
        assert(allocate_record24_storage(kRecord24MaxCount, hooks) == dummy);
        assert(env.alloc_calls == 2u && env.last_bytes == kRecord24MaxCount * 24u && env.fail_calls == 0u);

        // Overflow (0x0aaaaaab) skips allocator and invokes on_allocation_failure.
        assert(allocate_record24_storage(kRecord24MaxCount + 1u, hooks) == nullptr);
        assert(env.alloc_calls == 2u && env.fail_calls == 1u);

        // Null return from allocator invokes on_allocation_failure and returns null.
        env.next_ptr = nullptr;
        assert(allocate_record24_storage(3u, hooks) == nullptr);
        assert(env.alloc_calls == 3u && env.last_bytes == 72u && env.fail_calls == 2u);
    }

    // 41. source-375: copy_record24_range (empty, normal, null dst, overlapping 16+8 snapshot)
    {
        std::uint8_t src[72]{};
        std::uint8_t dst[72]{};
        for (unsigned i = 0; i < 72u; ++i) src[i] = static_cast<std::uint8_t>(0x10u + i);

        // Empty range returns destination unchanged.
        assert(copy_record24_range(src, src, dst) == dst);

        // Normal 3-record copy.
        std::uint8_t* end_ptr = copy_record24_range(src, src + 72u, dst);
        assert(end_ptr == dst + 72u);
        assert(std::memcmp(dst, src, 72u) == 0);

        // Null destination skips the first record's memory writes while advancing by 24 bytes.
        std::uint8_t* null_end = copy_record24_range(src, src + 24u, nullptr);
        assert(reinterpret_cast<std::uintptr_t>(null_end) == 24u);

        // Overlap dst = src + 8: 16-byte snapshot copies src[0..15] into [8..23] before
        // reading src[16..23] (which now holds original src[8..15]) into [24..31].
        std::uint8_t ov[40]{};
        for (unsigned i = 0; i < 40u; ++i) ov[i] = static_cast<std::uint8_t>(i + 1u);
        std::uint8_t* ov_end = copy_record24_range(ov, ov + 24u, ov + 8u);
        assert(ov_end == ov + 32u);
        for (unsigned i = 0; i < 16u; ++i) assert(ov[8u + i] == static_cast<std::uint8_t>(i + 1u));
        for (unsigned i = 0; i < 8u; ++i) assert(ov[24u + i] == static_cast<std::uint8_t>(i + 9u));
    }

    // 42. source-424: rotate_record24_range (no-ops, coprime, non-coprime gcd cycles, guards)
    {
        auto fill_rec = [](std::uint8_t* base, unsigned count) {
            for (unsigned r = 0; r < count; ++r) {
                for (unsigned b = 0; b < 24u; ++b) {
                    base[r * 24u + b] = static_cast<std::uint8_t>((r + 1u) * 16u + b);
                }
            }
        };
        auto check_order = [](const std::uint8_t* base, const std::vector<unsigned>& expected) {
            for (unsigned i = 0; i < expected.size(); ++i) {
                for (unsigned b = 0; b < 24u; ++b) {
                    assert(base[i * 24u + b] ==
                           static_cast<std::uint8_t>((expected[i] + 1u) * 16u + b));
                }
            }
        };

        const std::pair<unsigned, unsigned> cases[] = {
            {1u, 0u}, {1u, 1u}, {5u, 0u}, {5u, 5u},
            {5u, 2u}, {6u, 2u}, {6u, 4u}, {8u, 3u}, {12u, 4u}, {12u, 8u}, {9u, 6u}
        };
        for (auto [n, k] : cases) {
            // Surround with 1 sentinel record before and after.
            std::vector<std::uint8_t> buf((n + 2u) * 24u, 0xeeu);
            std::uint8_t* first = buf.data() + 24u;
            fill_rec(first, n);
            rotate_record24_range(first, first + k * 24u, first + n * 24u);
            std::vector<unsigned> exp;
            for (unsigned i = 0; i < n; ++i) exp.push_back((i + k) % n);
            check_order(first, exp);
            // Sentinels must be completely untouched.
            for (unsigned b = 0; b < 24u; ++b) {
                assert(buf[b] == 0xeeu);
                assert(buf[(n + 1u) * 24u + b] == 0xeeu);
            }
        }
    }

    // 43. source-445: append_record24 (external, grow, internal alias + interior rounding, null end)
    {
        std::uint8_t buf1[48]{};
        std::uint8_t buf2[96]{};
        for (unsigned i = 0; i < 48u; ++i) buf1[i] = static_cast<std::uint8_t>(0x30u + i);

        // External append without growth.
        Record24Vector vec{buf1, buf1 + 24u, buf1 + 48u};
        std::uint8_t ext[24]{};
        for (unsigned i = 0; i < 24u; ++i) ext[i] = static_cast<std::uint8_t>(0xa0u + i);
        unsigned grow_calls = 0;
        Record24AppendHooks hooks{};
        hooks.user_data = &grow_calls;
        hooks.grow = [](Record24Vector&, std::uint8_t*, void* ud) {
            ++*static_cast<unsigned*>(ud);
        };
        append_record24(vec, ext, hooks);
        assert(grow_calls == 0u);
        assert(vec.end == buf1 + 48u);
        assert(std::memcmp(buf1 + 24u, ext, 24u) == 0);

        // Internal alias append with growth AND interior byte offset (+13 rounds down to index 1).
        struct GrowEnv {
            std::uint8_t* dst = nullptr;
            std::uint8_t* seen_old_end = nullptr;
            unsigned calls = 0;
        } genv{buf2, nullptr, 0u};
        Record24AppendHooks gh{};
        gh.user_data = &genv;
        gh.grow = [](Record24Vector& v, std::uint8_t* old_end, void* ud) {
            auto* g = static_cast<GrowEnv*>(ud);
            ++g->calls;
            g->seen_old_end = old_end;
            const std::size_t bytes = static_cast<std::size_t>(v.end - v.begin);
            std::memcpy(g->dst, v.begin, bytes);
            // Poison old buffer to prove append reads rebased storage, not old source.
            std::memset(v.begin, 0xdd, bytes);
            v.begin = g->dst;
            v.end = g->dst + bytes;
            v.capacity_end = g->dst + 96u;
        };
        append_record24(vec, buf1 + 24u + 13u, gh);
        assert(genv.calls == 1u && genv.seen_old_end == buf1 + 48u);
        assert(vec.begin == buf2 && vec.end == buf2 + 72u);
        assert(std::memcmp(buf2 + 48u, ext, 24u) == 0);

        // Null end skips memory reads/writes and advances end from 0 to 24.
        Record24Vector null_vec{nullptr, nullptr, reinterpret_cast<std::uint8_t*>(48u)};
        append_record24(null_vec, ext);
        assert(reinterpret_cast<std::uintptr_t>(null_vec.end) == 24u);
    }

    // 44. source-376: erase_record28_range (clear fast path, noop, middle, prefix, suffix)
    {
        // Empty null vector clear fast path does not dereference storage.
        Record28Vector empty_vec{};
        Record28* out = reinterpret_cast<Record28*>(0x1234u);
        Record28** ret = erase_record28_range(empty_vec, &out, nullptr, nullptr);
        assert(ret == &out && out == nullptr && empty_vec.end == nullptr);

        auto make_rec28 = [](std::uint32_t tag) {
            Record28 r{};
            for (unsigned w = 0; w < 7u; ++w) r.words[w] = tag * 100u + w;
            return r;
        };
        Record28 storage[5];
        for (unsigned i = 0; i < 5u; ++i) storage[i] = make_rec28(i + 1u);
        Record28Vector vec{storage, storage + 5, storage + 5};

        // No-op empty range [2, 2).
        ret = erase_record28_range(vec, &out, storage + 2, storage + 2);
        assert(ret == &out && out == storage + 2 && vec.end == storage + 5);

        // Middle erase [1, 3): compacts elements 3, 4 into slots 1, 2; end -> storage + 3.
        ret = erase_record28_range(vec, &out, storage + 1, storage + 3);
        assert(ret == &out && out == storage + 1 && vec.end == storage + 3);
        assert(storage[0].words[0] == 100u);
        assert(storage[1].words[0] == 400u && storage[1].words[6] == 406u);
        assert(storage[2].words[0] == 500u && storage[2].words[6] == 506u);

        // Full clear fast path [begin, end): sets end = begin without modifying elements.
        ret = erase_record28_range(vec, &out, vec.begin, vec.end);
        assert(ret == &out && out == storage && vec.end == storage);
        assert(storage[0].words[0] == 100u && storage[2].words[0] == 500u);
    }

    // 45. source-392: copy_record44_range (empty, field-by-field copy preserving bytes 25..27)
    {
        Record44 src[2]{};
        Record44 dst[2]{};
        for (unsigned i = 0; i < 2u; ++i) {
            const std::uint32_t b = (i + 1u) * 0x100u;
            src[i].word0 = b + 0u;
            src[i].word4 = b + 1u;
            src[i].word8 = b + 2u;
            src[i].word12 = b + 3u;
            src[i].word16 = b + 4u;
            src[i].word20 = b + 5u;
            src[i].byte24 = static_cast<std::uint8_t>(0x50u + i);
            src[i].untouched25[0] = 0x11u;
            src[i].untouched25[1] = 0x22u;
            src[i].untouched25[2] = 0x33u;
            src[i].word28 = b + 7u;
            src[i].word32 = b + 8u;
            src[i].word36 = b + 9u;
            src[i].word40 = b + 10u;

            dst[i].untouched25[0] = static_cast<std::uint8_t>(0xa0u + i);
            dst[i].untouched25[1] = static_cast<std::uint8_t>(0xb0u + i);
            dst[i].untouched25[2] = static_cast<std::uint8_t>(0xc0u + i);
        }

        // Empty range does not dereference pointers.
        assert(copy_record44_range(nullptr, nullptr, dst) == dst);

        Record44* end_ptr = copy_record44_range(src, src + 2, dst);
        assert(end_ptr == dst + 2);
        for (unsigned i = 0; i < 2u; ++i) {
            assert(dst[i].word0 == src[i].word0 && dst[i].word20 == src[i].word20);
            assert(dst[i].byte24 == src[i].byte24);
            // Bytes 25..27 MUST keep destination sentinels untouched!
            assert(dst[i].untouched25[0] == static_cast<std::uint8_t>(0xa0u + i));
            assert(dst[i].untouched25[1] == static_cast<std::uint8_t>(0xb0u + i));
            assert(dst[i].untouched25[2] == static_cast<std::uint8_t>(0xc0u + i));
            assert(dst[i].word28 == src[i].word28 && dst[i].word40 == src[i].word40);
        }
    }

    // 46. source-420: copy_retain_record48 (4 retains, duplicate, self-copy, wrap, no release)
    {
        RetainedRecordHeader h0{0x11u, 10u};
        RetainedRecordHeader h1{0x22u, 0xffffffffu}; // tests modular 32-bit increment -> 0
        RetainedRecordHeader old_dst{0x33u, 7u};

        RetainedRecord48 src{};
        src.retained[0] = &h0;
        src.retained[1] = nullptr;
        src.retained[2] = &h0; // duplicate pointer: retains twice
        src.retained[3] = &h1;
        for (unsigned i = 0; i < 8u; ++i) src.words[i] = 0x9000u + i;

        RetainedRecord48 dst{};
        dst.retained[0] = &old_dst;
        dst.retained[1] = &old_dst;

        assert(copy_retain_record48(dst, src) == &dst);
        assert(h0.references == 12u);
        assert(h1.references == 0u);
        assert(old_dst.references == 7u); // overwritten without release
        assert(dst.retained[0] == &h0 && dst.retained[1] == nullptr &&
               dst.retained[2] == &h0 && dst.retained[3] == &h1);
        for (unsigned i = 0; i < 8u; ++i) assert(dst.words[i] == 0x9000u + i);

        // Self-copy still retains every non-null slot once.
        assert(copy_retain_record48(dst, dst) == &dst);
        assert(h0.references == 14u && h1.references == 1u);
    }

    // 47. source-1311: copy_retain_record48_range (empty, multi-record, null destination)
    {
        RetainedRecordHeader h_a{1u, 0u};
        RetainedRecordHeader h_b{2u, 5u};
        RetainedRecord48 src[2]{};
        src[0].retained[0] = &h_a;
        src[0].retained[3] = &h_b;
        src[0].words[0] = 0x1111u;
        src[1].retained[1] = &h_b;
        src[1].words[7] = 0x7777u;

        RetainedRecord48 dst[2]{};
        assert(copy_retain_record48_range(src, src, dst) == dst);
        assert(h_a.references == 0u && h_b.references == 5u);

        // Null destination skips the first write and retain while advancing by sizeof(RetainedRecord48).
        RetainedRecord48* null_end = copy_retain_record48_range(src, src + 1, nullptr);
        assert(reinterpret_cast<std::uintptr_t>(null_end) == sizeof(RetainedRecord48));
        assert(h_a.references == 0u && h_b.references == 5u);

        RetainedRecord48* out_end = copy_retain_record48_range(src, src + 2, dst);
        assert(out_end == dst + 2);
        assert(h_a.references == 1u && h_b.references == 7u);
        assert(dst[0].words[0] == 0x1111u && dst[1].words[7] == 0x7777u);
    }

    // 48. source-917: default_construct_record48_range (partial zeroing + preserved fields + null skip)
    {
        // Zero count with null pointer is a no-op; count=1 with null skips without dereferencing.
        default_construct_record48_range(nullptr, 0u);
        default_construct_record48_range(nullptr, 1u);

        PartialRecord48 recs[3];
        for (unsigned i = 0; i < 3u; ++i) {
            for (unsigned w = 0; w < 9u; ++w) recs[i].zeroed_words[w] = 0xccccccccu;
            recs[i].preserved_word = 0xdead0000u + i;
            recs[i].zeroed_word40 = 0xccccccccu;
            recs[i].zeroed_byte44 = 0xccu;
            recs[i].preserved_tail[0] = static_cast<std::uint8_t>(0x71u + i);
            recs[i].preserved_tail[1] = static_cast<std::uint8_t>(0x81u + i);
            recs[i].preserved_tail[2] = static_cast<std::uint8_t>(0x91u + i);
        }

        default_construct_record48_range(recs, 2u);
        for (unsigned i = 0; i < 2u; ++i) {
            for (unsigned w = 0; w < 9u; ++w) assert(recs[i].zeroed_words[w] == 0u);
            assert(recs[i].preserved_word == 0xdead0000u + i);
            assert(recs[i].zeroed_word40 == 0u);
            assert(recs[i].zeroed_byte44 == 0u);
            assert(recs[i].preserved_tail[0] == static_cast<std::uint8_t>(0x71u + i));
            assert(recs[i].preserved_tail[1] == static_cast<std::uint8_t>(0x81u + i));
            assert(recs[i].preserved_tail[2] == static_cast<std::uint8_t>(0x91u + i));
        }
        // Third element beyond count must remain untouched.
        assert(recs[2].zeroed_words[0] == 0xccccccccu);
        assert(recs[2].zeroed_word40 == 0xccccccccu);
        assert(recs[2].zeroed_byte44 == 0xccu);
    }

    // 49. source-568: copy_construct_record68 (normal copy + forward/tail-snapshot overlap)
    {
        Record68 src{};
        for (unsigned i = 0; i < 13u; ++i) src.fields[i] = 0x100u + i;
        for (unsigned i = 0; i < 4u; ++i) src.tail[i] = 0x200u + i;
        Record68 dst{};
        assert(copy_construct_record68(dst, src) == &dst);
        for (unsigned i = 0; i < 13u; ++i) assert(dst.fields[i] == 0x100u + i);
        for (unsigned i = 0; i < 4u; ++i) assert(dst.tail[i] == 0x200u + i);

        // Overlapping dst = &words[1], src = &words[0]:
        // Forward scalar copies propagate words[0] across words[1..13], then
        // the 16-byte tail snapshot reads words[13..16] (where words[13] is now words[0])
        // BEFORE storing into words[14..17]!
        std::uint32_t buf[18];
        for (unsigned i = 0; i < 18u; ++i) buf[i] = 0x500u + i;
        auto* ov_src = reinterpret_cast<const Record68*>(&buf[0]);
        auto* ov_dst = reinterpret_cast<Record68*>(&buf[1]);
        assert(copy_construct_record68(*ov_dst, *ov_src) == ov_dst);
        for (unsigned i = 1; i <= 13u; ++i) assert(buf[i] == 0x500u);
        assert(buf[14] == 0x500u);
        assert(buf[15] == 0x50eu);
        assert(buf[16] == 0x50fu);
        assert(buf[17] == 0x510u);
    }

    // 50. source-567: copy_record68_range (empty, multi-record, null destination)
    {
        Record68 src[2]{};
        for (unsigned r = 0; r < 2u; ++r) {
            for (unsigned i = 0; i < 13u; ++i) src[r].fields[i] = (r + 1u) * 1000u + i;
            for (unsigned i = 0; i < 4u; ++i) src[r].tail[i] = (r + 1u) * 2000u + i;
        }
        Record68 dst[2]{};
        assert(copy_record68_range(src, src, dst) == dst);

        // Null destination skips the first write while advancing by 68 bytes.
        Record68* null_end = copy_record68_range(src, src + 1, nullptr);
        assert(reinterpret_cast<std::uintptr_t>(null_end) == sizeof(Record68));

        Record68* end_ptr = copy_record68_range(src, src + 2, dst);
        assert(end_ptr == dst + 2);
        assert(std::memcmp(dst, src, sizeof(dst)) == 0);
    }

    // 51. shader_boolean_register.S: register_shader_boolean_callback
    {
        struct RegLog {
            std::vector<std::string> events;
            ShaderBooleanCallbackDescriptor* expected_desc = nullptr;
            ShaderBooleanCallbackFn expected_old_cb = nullptr;
            ShaderBooleanCallbackFn expected_new_cb = nullptr;
        };
        ShaderBooleanCallbackDescriptor desc{};
        desc.header_00 = 0x11223344u;
        desc.reserved_08 = 0x55667788u;
        desc.flags = 0x01u;
        ShaderBooleanCallbackDescriptor sentinel_desc{};
        desc.self_descriptor = &sentinel_desc;
        desc.callback = nullptr;

        RegLog log{{}, &desc, nullptr, apply_shader_boolean_callback};
        ShaderBooleanRegisterHooks hooks{};
        hooks.user_data = &log;
        hooks.remove_slot = [](ShaderBooleanCallbackDescriptor* d, void* ud) {
            auto* l = static_cast<RegLog*>(ud);
            assert(d == l->expected_desc);
            // Must observe pre-update self_descriptor & callback during remove.
            assert(d->self_descriptor != d);
            assert(d->callback == l->expected_old_cb);
            l->events.push_back("remove");
        };
        hooks.register_slot = [](ShaderBooleanCallbackDescriptor* d,
                                 std::uint32_t slot,
                                 void* ud) {
            auto* l = static_cast<RegLog*>(ud);
            assert(d == l->expected_desc);
            assert(slot == kShaderBooleanCallbackSlot);
            assert(d->self_descriptor == d);
            assert(d->callback == l->expected_new_cb);
            l->events.push_back("register");
        };

        // Null callback does nothing even when bit 0 is set.
        register_shader_boolean_callback(desc, nullptr, hooks);
        assert(log.events.empty());
        assert(desc.self_descriptor == &sentinel_desc);
        assert(desc.callback == nullptr);

        // Flags bit 0 set: remove_slot first, then write fields, then register_slot(0x14b).
        register_shader_boolean_callback(desc, apply_shader_boolean_callback, hooks);
        assert((log.events == std::vector<std::string>{"remove", "register"}));
        assert(desc.self_descriptor == &desc);
        assert(desc.callback == apply_shader_boolean_callback);
        assert(desc.header_00 == 0x11223344u && desc.reserved_08 == 0x55667788u);

        // Flags bit 0 clear (other bits set): skips remove_slot, writes fields, calls register_slot.
        log.events.clear();
        desc.flags = 0xfeu;
        desc.self_descriptor = &sentinel_desc;
        desc.callback = nullptr;
        register_shader_boolean_callback(desc, apply_shader_boolean_callback, hooks);
        assert((log.events == std::vector<std::string>{"register"}));
        assert(desc.self_descriptor == &desc);
        assert(desc.callback == apply_shader_boolean_callback);

        // Invoke registered callback end-to-end.
        ShaderBooleanState bstate{};
        const std::uint8_t on = 7u;
        desc.callback(bstate, &on);
        assert(bstate.enabled == 1u);
    }

    // 52. shader_basic2d_ctor.S: init_basic2d_shader (wsShaderBasic2d)
    {
        static const char kB2Handles[16] = {1};
        const char* v_names[] = {
            "matWorldViewProj", "gMtxTexture", "lightPoints", "cameraPos",
            "matWorld", "matWorldInverse", "g_fakeWall", "g_fakeFloor"
        };
        const char* p_names[] = {
            "g_paletteV", "lightDiffuse", "lightSpecular", "lightAmbient",
            "lightPoints", "g_lightFalloffDistance", "g_attenuationFactor", "g_screenSize"
        };
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 8;
        for (int i = 0; i < 8; ++i) {
            vtab.handles[i] = &kB2Handles[i];
            vtab.names[i] = v_names[i];
        }
        ptab.count = 8;
        for (int i = 0; i < 8; ++i) {
            ptab.handles[i] = &kB2Handles[8 + i];
            ptab.names[i] = p_names[i];
        }

        ShaderProgramEntry programs[6]{};
        programs[3] = {0x3001u, &vtab.base, 0x3002u, &ptab.base};
        programs[4] = {0x4001u, &vtab.base, 0x4002u, &ptab.base};

        struct B2Ctx {
            std::vector<std::pair<bool, std::string>> order;
            bool common_called = false;
            ConstantTable* pixel = nullptr;
        };
        B2Ctx ctx{{}, false, &ptab.base};
        ShaderCtorHooks hooks{};
        hooks.programs = programs;
        hooks.program_count = 6;
        hooks.user_data = &ctx;
        hooks.lookup_parameter = [](ConstantTable* tbl, const char* name, void* ud) {
            auto* c = static_cast<B2Ctx*>(ud);
            c->order.emplace_back(tbl == c->pixel, name);
            return lookup_shader_parameter(tbl, name);
        };
        hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void*, void* ud) {
            static_cast<B2Ctx*>(ud)->common_called = true;
        };

        Basic2dShader b2{};
        for (float& f : b2.matrix_98) f = 9.0f;
        for (float& f : b2.matrix_d8) f = 8.0f;
        for (float& f : b2.matrix_118) f = 7.0f;
        b2.padding_159[0] = 0xabu;
        b2.padding_159[1] = 0xcdu;
        b2.padding_159[2] = 0xefu;

        init_basic2d_shader(b2, 3u, hooks);
        assert(b2.base.vtable == kWsShaderBasic2dVtable);
        assert(b2.vertex_shader == 0x3001u && b2.pixel_shader == 0x3002u);
        assert(b2.world_view_projection == &kB2Handles[0]);
        assert(b2.texture_matrix == &kB2Handles[1]);
        assert(b2.vertex_light_points == &kB2Handles[2]);
        assert(b2.camera_pos == &kB2Handles[3]);
        assert(b2.world_matrix == &kB2Handles[4]);
        assert(b2.world_inverse == &kB2Handles[5]);
        assert(b2.fake_wall == &kB2Handles[6]);
        assert(b2.fake_floor == &kB2Handles[7]);
        assert(b2.palette_v == &kB2Handles[8]);
        assert(b2.light_diffuse == &kB2Handles[9]);
        assert(b2.light_specular == &kB2Handles[10]);
        assert(b2.light_ambient == &kB2Handles[11]);
        assert(b2.pixel_light_points == &kB2Handles[12]);
        assert(b2.light_falloff_distance == &kB2Handles[13]);
        assert(b2.attenuation_factor == &kB2Handles[14]);
        assert(b2.screen_size == &kB2Handles[15]);
        assert(b2.is_index_3 == 1u);
        assert(!ctx.common_called);
        assert(b2.padding_159[0] == 0xabu && b2.padding_159[1] == 0xcdu &&
               b2.padding_159[2] == 0xefu);
        for (float f : b2.matrix_98) assert(f == 0.0f);
        for (float f : b2.matrix_d8) assert(f == 0.0f);
        for (float f : b2.matrix_118) assert(f == 0.0f);

        const std::vector<std::pair<bool, std::string>> expected_order = {
            {true, "g_paletteV"},
            {true, "lightDiffuse"},
            {true, "lightSpecular"},
            {true, "lightAmbient"},
            {false, "lightPoints"},
            {true, "lightPoints"},
            {true, "g_lightFalloffDistance"},
            {true, "g_attenuationFactor"},
            {false, "cameraPos"},
            {false, "matWorld"},
            {false, "matWorldInverse"},
            {false, "g_fakeWall"},
            {false, "g_fakeFloor"},
            {true, "g_screenSize"},
        };
        assert(ctx.order == expected_order);

        // Non-3 index clears is_index_3.
        init_basic2d_shader(b2, 4u, hooks);
        assert(b2.is_index_3 == 0u);
        assert(b2.vertex_shader == 0x4001u && b2.pixel_shader == 0x4002u);
    }

    // 53. shader_drift_ctor.S: init_drift_shader (wsShaderDrift)
    {
        static const char kDriftHandles[4] = {1};
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 3;
        vtab.handles[0] = &kDriftHandles[0];
        vtab.names[0] = "matWorldViewProj";
        vtab.handles[1] = &kDriftHandles[1];
        vtab.names[1] = "gMtxTexture";
        vtab.handles[2] = &kDriftHandles[2];
        vtab.names[2] = "driftIconParams";
        ptab.count = 1;
        ptab.handles[0] = &kDriftHandles[3];
        ptab.names[0] = "driftIconParams";

        struct DriftCtx {
            std::uint32_t requested_index = 0xffffffffu;
            bool common_called = false;
            ShaderProgramEntry entry{};
        };
        DriftCtx ctx{0xffffffffu, false, {0xe001u, &vtab.base, 0xe002u, &ptab.base}};
        ShaderCtorHooks hooks{};
        hooks.user_data = &ctx;
        hooks.resolve_program = [](std::uint32_t index, void* ud) {
            auto* c = static_cast<DriftCtx*>(ud);
            c->requested_index = index;
            return c->entry;
        };
        hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void*, void* ud) {
            static_cast<DriftCtx*>(ud)->common_called = true;
        };

        DriftShader drift{};
        for (float& f : drift.icon_matrix_164) f = 42.0f;
        for (float& f : drift.basic2d.matrix_98) f = 13.0f;
        init_drift_shader(drift, hooks);

        assert(ctx.requested_index == kDriftProgramIndex);
        assert(drift.basic2d.base.vtable == kWsShaderDriftVtable);
        assert(drift.basic2d.world_view_projection == &kDriftHandles[0]);
        assert(drift.basic2d.texture_matrix == &kDriftHandles[1]);
        assert(drift.basic2d.is_index_3 == 0u);
        assert(drift.vertex_drift_icon_params == &kDriftHandles[2]);
        assert(drift.pixel_drift_icon_params == &kDriftHandles[3]);
        for (float f : drift.basic2d.matrix_98) assert(f == 0.0f);
        for (float f : drift.icon_matrix_164) assert(f == 0.0f);
        assert(!ctx.common_called);
    }

    // 54. shader_drawprim_ctor.S: init_draw_prim_shader (wsShaderDrawPrim)
    {
        static const char kDpHandles[10] = {1};
        const char* v_names[] = {"matWorldViewProj", "gMtxTexture", "matWorld"};
        const char* p_names[] = {
            "matInvProj", "matInvViewProj", "g_softness", "g_distortionScale",
            "datLightPos", "datLightCol", "eyeDir"
        };
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 3;
        for (int i = 0; i < 3; ++i) {
            vtab.handles[i] = &kDpHandles[i];
            vtab.names[i] = v_names[i];
        }
        ptab.count = 7;
        for (int i = 0; i < 7; ++i) {
            ptab.handles[i] = &kDpHandles[3 + i];
            ptab.names[i] = p_names[i];
        }

        ShaderProgramEntry programs[0x12]{};
        programs[0x10] = {0x1001u, &vtab.base, 0x1002u, &ptab.base};
        programs[0x11] = {0x1101u, &vtab.base, 0x1102u, &ptab.base};

        struct DpCtx {
            DrawPrimShader* shader = nullptr;
            std::vector<std::string> order;
            std::uint8_t flag_seen_at_eye_dir = 0xffu;
            bool common_called = false;
        };
        DrawPrimShader dp{};
        for (std::uint32_t i = 0; i < 16u; ++i) dp.untouched_58[i] = 0xde000000u + i;

        DpCtx ctx{&dp, {}, 0xffu, false};
        ShaderCtorHooks hooks{};
        hooks.programs = programs;
        hooks.program_count = 0x12;
        hooks.user_data = &ctx;
        hooks.lookup_parameter = [](ConstantTable* tbl, const char* name, void* ud) {
            auto* c = static_cast<DpCtx*>(ud);
            c->order.emplace_back(name);
            if (std::strcmp(name, "eyeDir") == 0) {
                c->flag_seen_at_eye_dir = c->shader->is_index_11;
            }
            return lookup_shader_parameter(tbl, name);
        };
        hooks.init_common = [](ShaderBase& base, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void* obj, void* ud) {
            auto* c = static_cast<DpCtx*>(ud);
            assert(obj == c->shader && &base == &c->shader->base);
            c->common_called = true;
        };

        init_draw_prim_shader(dp, 0x11u, hooks);
        assert(dp.base.vtable == kWsShaderDrawPrimVtable);
        assert(dp.is_index_11 == 1u);
        assert(ctx.flag_seen_at_eye_dir == 1u);
        assert(dp.world_view_projection == &kDpHandles[0]);
        assert(dp.texture_matrix == &kDpHandles[1]);
        assert(dp.world_matrix == &kDpHandles[2]);
        assert(dp.inv_proj == &kDpHandles[3]);
        assert(dp.inv_view_proj == &kDpHandles[4]);
        assert(dp.softness == &kDpHandles[5]);
        assert(dp.distortion_scale == &kDpHandles[6]);
        assert(dp.light_pos == &kDpHandles[7]);
        assert(dp.light_col == &kDpHandles[8]);
        assert(dp.eye_dir == &kDpHandles[9]);
        assert(ctx.common_called);
        for (std::uint32_t i = 0; i < 16u; ++i) {
            assert(dp.untouched_58[i] == 0xde000000u + i);
        }
        assert((ctx.order == std::vector<std::string>{
            "matWorldViewProj", "gMtxTexture", "matWorld", "matInvProj",
            "matInvViewProj", "g_softness", "g_distortionScale", "datLightPos",
            "datLightCol", "eyeDir"
        }));

        // Non-0x11 index clears is_index_11 before eyeDir lookup.
        ctx.order.clear();
        ctx.flag_seen_at_eye_dir = 0xffu;
        init_draw_prim_shader(dp, 0x10u, hooks);
        assert(dp.is_index_11 == 0u && ctx.flag_seen_at_eye_dir == 0u);
    }

    // 55. shader_depthwrite_ctor.S: init_depth_write_shader (wsShaderDepthWrite)
    {
        static const char kDwHandles[3] = {1};
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 3;
        vtab.handles[0] = &kDwHandles[0];
        vtab.names[0] = "matWorldViewProj";
        vtab.handles[1] = &kDwHandles[1];
        vtab.names[1] = "matWorld";
        vtab.handles[2] = &kDwHandles[2];
        vtab.names[2] = "matWorldRot";

        ShaderProgramEntry programs[8]{};
        programs[5] = {0x5001u, &vtab.base, 0x5002u, &ptab.base};

        struct DwCtx {
            DepthWriteShader* shader = nullptr;
            std::vector<std::string> order;
            float seen_transform0_at_rot = 0.0f;
            bool common_called = false;
        };
        DepthWriteShader dw{};
        for (float& f : dw.transform) f = 99.0f;

        DwCtx ctx{&dw, {}, 0.0f, false};
        ShaderCtorHooks hooks{};
        hooks.programs = programs;
        hooks.program_count = 8;
        hooks.user_data = &ctx;
        hooks.lookup_parameter = [](ConstantTable* tbl, const char* name, void* ud) {
            auto* c = static_cast<DwCtx*>(ud);
            c->order.emplace_back(name);
            if (std::strcmp(name, "matWorldRot") == 0) {
                // Transform is initialized AFTER the 3 lookups in VA 0x577f9b..0x57802e.
                c->seen_transform0_at_rot = c->shader->transform[0];
            }
            return lookup_shader_parameter(tbl, name);
        };
        hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void* obj, void* ud) {
            auto* c = static_cast<DwCtx*>(ud);
            assert(obj == c->shader);
            // Identity transform must be written before init_common runs.
            assert_identity_4x4(c->shader->transform);
            c->common_called = true;
        };

        init_depth_write_shader(dw, 5u, 0x12345678u, hooks);
        assert(dw.base.vtable == kWsShaderDepthWriteVtable);
        assert(dw.shader_index == 5u && dw.argument_5c == 0x12345678u);
        assert(dw.world_view_projection == &kDwHandles[0]);
        assert(dw.world_matrix == &kDwHandles[1]);
        assert(dw.world_rot == &kDwHandles[2]);
        assert(ctx.seen_transform0_at_rot == 99.0f);
        assert_identity_4x4(dw.transform);
        assert(ctx.common_called);
        assert((ctx.order == std::vector<std::string>{
            "matWorldViewProj", "matWorld", "matWorldRot"
        }));
    }

    // 56. shader_fxaa_ctor.S: init_fxaa_shader (wsShaderFXAA)
    {
        static const char kFxHandles[4] = {1};
        MockConstantTable vtab{}, ptab1{}, ptab2{};
        init_mock_table(vtab);
        init_mock_table(ptab1);
        init_mock_table(ptab2);
        vtab.count = 2;
        vtab.handles[0] = &kFxHandles[0];
        vtab.names[0] = "matWorldViewProj";
        vtab.handles[1] = &kFxHandles[1];
        vtab.names[1] = "gBufferInfo";
        ptab1.count = 2;
        ptab1.handles[0] = &kFxHandles[2];
        ptab1.names[0] = "gBufferInfo";
        ptab1.handles[1] = nullptr;
        ptab1.names[1] = nullptr;
        ptab2.count = 1;
        ptab2.handles[0] = &kFxHandles[3];
        ptab2.names[0] = "g_finalTone";

        struct FxCtx {
            FxaaShader* shader = nullptr;
            ConstantTable* sentinel_pixel = nullptr;
            ConstantTable* swapped_pixel = nullptr;
            bool saw_pre_pixel_during_vertex = false;
            std::uint32_t requested_index = 0xffffffffu;
            bool common_called = false;
            ShaderProgramEntry entry{};
        };
        FxaaShader fx{};
        fx.pixel_constants = &ptab2.base; // Sentinel before ctor overwrites pixel pointers.
        fx.reserved_80 = 0xaaaa0080u;
        fx.reserved_84 = 0xbbbb0084u;

        FxCtx ctx{&fx, &ptab2.base, &ptab2.base, false, 0xffffffffu, false,
                  {0xbc01u, &vtab.base, 0xbc02u, &ptab1.base}};
        vtab.hook_ctx = &ctx;
        vtab.on_query = [](MockConstantTable* self, const char* name) {
            auto* c = static_cast<FxCtx*>(self->hook_ctx);
            if (std::strcmp(name, "matWorldViewProj") == 0) {
                c->saw_pre_pixel_during_vertex =
                    (c->shader->pixel_constants == c->sentinel_pixel);
            }
        };
        ptab1.hook_ctx = &ctx;
        ptab1.on_query = [](MockConstantTable* self, const char* name) {
            auto* c = static_cast<FxCtx*>(self->hook_ctx);
            if (std::strcmp(name, "gBufferInfo") == 0) {
                // Swap pixel_constants mid-ctor to confirm reload before g_finalTone.
                c->shader->pixel_constants = c->swapped_pixel;
            }
        };

        ShaderCtorHooks hooks{};
        hooks.user_data = &ctx;
        hooks.resolve_program = [](std::uint32_t index, void* ud) {
            auto* c = static_cast<FxCtx*>(ud);
            c->requested_index = index;
            return c->entry;
        };
        hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void*, void* ud) {
            static_cast<FxCtx*>(ud)->common_called = true;
        };

        init_fxaa_shader(fx, 1920u, 1080u, hooks);
        assert(ctx.requested_index == kFxaaProgramIndex);
        assert(ctx.saw_pre_pixel_during_vertex);
        assert(!ctx.common_called);
        assert(fx.base.vtable == kWsShaderFxaaVtable);
        assert(fx.vertex_shader == 0xbc01u && fx.pixel_shader == 0xbc02u);
        assert(fx.world_view_projection == &kFxHandles[0]);
        assert(fx.vertex_buffer_info == &kFxHandles[1]);
        assert(fx.pixel_buffer_info == &kFxHandles[2]);
        assert(fx.final_tone == &kFxHandles[3]);
        assert(fx.width == 1920.0f && fx.height == 1080.0f);
        assert(fx.half_texel_x == 0.5f / 1920.0f);
        assert(fx.half_texel_y == 0.5f / 1080.0f);
        assert(fx.inv_width == 1.0f / 1920.0f);
        assert(fx.inv_height == 1.0f / 1080.0f);
        assert(fx.reserved_80 == 0u && fx.reserved_84 == 0u);

        // Verify high-bit unsigned 32-bit dimension conversion (0xa071b0 +2^32 path).
        ptab1.on_query = nullptr;
        vtab.on_query = nullptr;
        init_fxaa_shader(fx, 0x80000000u, 0xffffffffu, hooks);
        assert(fx.width == 2147483648.0f);
        assert(fx.height == 4294967296.0f);
        assert(fx.half_texel_x == 0.5f / 2147483648.0f);
        assert(fx.inv_height == 1.0f / 4294967296.0f);
    }

    // 57. shader_global_resource_construct.S: init_decal_shader (wsShaderDecal)
    {
        static const char kDecalHandle = 1;
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 1;
        vtab.handles[0] = &kDecalHandle;
        vtab.names[0] = "matWorldViewProj";

        struct DecalCtx {
            DecalShader* shader = nullptr;
            std::uint32_t requested_index = 0xffffffffu;
            bool common_called = false;
            ShaderProgramEntry entry{};
        };
        DecalShader decal{};
        DecalCtx ctx{&decal, 0xffffffffu, false,
                     {0x8001u, &vtab.base, 0x8002u, &ptab.base}};
        ShaderCtorHooks hooks{};
        hooks.user_data = &ctx;
        hooks.resolve_program = [](std::uint32_t index, void* ud) {
            auto* c = static_cast<DecalCtx*>(ud);
            c->requested_index = index;
            return c->entry;
        };
        hooks.init_common = [](ShaderBase& base, ConstantTable* vc, ConstantTable* pc,
                               ParameterHandle*, void* obj, void* ud) {
            auto* c = static_cast<DecalCtx*>(ud);
            assert(obj == c->shader && &base == &c->shader->base);
            assert(vc == c->shader->vertex_constants && pc == c->shader->pixel_constants);
            c->common_called = true;
        };

        init_decal_shader(decal, hooks);
        assert(ctx.requested_index == kDecalProgramIndex);
        assert(decal.base.vtable == kWsShaderDecalVtable);
        assert(decal.vertex_shader == 0x8001u && decal.pixel_shader == 0x8002u);
        assert(decal.world_view_projection == &kDecalHandle);
        assert(ctx.common_called);
    }

    // 58. shader_camera_environment_set.S: init_car_paint_shader (wsShaderCarPaint)
    {
        static const char kCpHandles[4] = {1};
        const char* v_names[] = {
            "matWorldViewProj", "matInvView", "vCameraPos", "mudScratchChromeBlend"
        };
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 4;
        for (int i = 0; i < 4; ++i) {
            vtab.handles[i] = &kCpHandles[i];
            vtab.names[i] = v_names[i];
        }

        struct CpCtx {
            CarPaintShader* shader = nullptr;
            std::uint32_t requested_index = 0xffffffffu;
            std::vector<std::string> order;
            bool common_called = false;
            ShaderProgramEntry entry{};
        };
        CarPaintShader cp{};
        cp.member_5c = 0x1111u;
        cp.member_b0 = 0x2222u;
        cp.member_b4 = 0x3333u;

        CpCtx ctx{&cp, 0xffffffffu, {}, false,
                  {0x8c01u, &vtab.base, 0x8c02u, &ptab.base}};
        ShaderCtorHooks hooks{};
        hooks.user_data = &ctx;
        hooks.resolve_program = [](std::uint32_t index, void* ud) {
            auto* c = static_cast<CpCtx*>(ud);
            c->requested_index = index;
            return c->entry;
        };
        hooks.lookup_parameter = [](ConstantTable* tbl, const char* name, void* ud) {
            auto* c = static_cast<CpCtx*>(ud);
            c->order.emplace_back(name);
            return lookup_shader_parameter(tbl, name);
        };
        hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void* obj, void* ud) {
            auto* c = static_cast<CpCtx*>(ud);
            assert(obj == c->shader);
            c->common_called = true;
        };

        init_car_paint_shader(cp, 0x42424242u, hooks);
        assert(ctx.requested_index == kCarPaintProgramIndex);
        assert(cp.base.vtable == kWsShaderCarPaintVtable);
        assert(cp.argument_58 == 0x42424242u);
        assert(cp.member_5c == 0u && cp.member_b0 == 0u && cp.member_b4 == 0u);
        assert_identity_4x4(cp.transform);
        assert(cp.world_view_projection == &kCpHandles[0]);
        assert(cp.inverse_view == &kCpHandles[1]);
        assert(cp.camera_position == &kCpHandles[2]);
        assert(cp.mud_scratch_chrome_blend == &kCpHandles[3]);
        assert(ctx.common_called);
        assert((ctx.order == std::vector<std::string>{
            "matWorldViewProj", "matInvView", "vCameraPos", "mudScratchChromeBlend"
        }));
    }

    // 59. shader_skin_matrix_array_set.S: init_shadow_gen_shader (wsShaderShadowGen)
    {
        static const char kSgHandles[2] = {1};
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 2;
        vtab.handles[0] = &kSgHandles[0];
        vtab.names[0] = "matWorldViewProj";
        vtab.handles[1] = &kSgHandles[1];
        vtab.names[1] = "skinMatrixArray";

        ShaderProgramEntry programs[10]{};
        programs[7] = {0x7001u, &vtab.base, 0x7002u, &ptab.base};

        struct SgCtx {
            ShadowGenShader* shader = nullptr;
            std::vector<std::string> order;
            bool common_called = false;
        };
        ShadowGenShader sg{};
        SgCtx ctx{&sg, {}, false};
        ShaderCtorHooks hooks{};
        hooks.programs = programs;
        hooks.program_count = 10;
        hooks.user_data = &ctx;
        hooks.lookup_parameter = [](ConstantTable* tbl, const char* name, void* ud) {
            auto* c = static_cast<SgCtx*>(ud);
            c->order.emplace_back(name);
            return lookup_shader_parameter(tbl, name);
        };
        hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void* obj, void* ud) {
            auto* c = static_cast<SgCtx*>(ud);
            assert(obj == c->shader);
            c->common_called = true;
        };

        init_shadow_gen_shader(sg, 7u, hooks);
        assert(sg.base.vtable == kWsShaderShadowGenVtable);
        assert(sg.shader_index == 7u);
        assert_identity_4x4(sg.transform);
        assert(sg.vertex_shader == 0x7001u && sg.pixel_shader == 0x7002u);
        assert(sg.world_view_projection == &kSgHandles[0]);
        assert(sg.skin_matrix_array == &kSgHandles[1]);
        assert(ctx.common_called);
        assert((ctx.order == std::vector<std::string>{
            "matWorldViewProj", "skinMatrixArray"
        }));
    }

    // 60. shader_material_diffuse_set.S: init_debug_shader (wsShaderDebug)
    {
        static const char kDbgHandles[3] = {1};
        MockConstantTable vtab{}, ptab{};
        init_mock_table(vtab);
        init_mock_table(ptab);
        vtab.count = 1;
        vtab.handles[0] = &kDbgHandles[0];
        vtab.names[0] = "matWorldViewProj";
        ptab.count = 2;
        ptab.handles[0] = &kDbgHandles[1];
        ptab.names[0] = "diffuse";
        ptab.handles[1] = &kDbgHandles[2];
        ptab.names[1] = "g_vTextureDims";

        ShaderProgramEntry programs[12]{};
        programs[9] = {0x9001u, &vtab.base, 0x9002u, &ptab.base};

        struct DbgCtx {
            std::vector<std::pair<bool, std::string>> order;
            ConstantTable* pixel = nullptr;
            bool common_called = false;
        };
        DbgCtx ctx{{}, &ptab.base, false};
        ShaderCtorHooks hooks{};
        hooks.programs = programs;
        hooks.program_count = 12;
        hooks.user_data = &ctx;
        hooks.lookup_parameter = [](ConstantTable* tbl, const char* name, void* ud) {
            auto* c = static_cast<DbgCtx*>(ud);
            c->order.emplace_back(tbl == c->pixel, name);
            return lookup_shader_parameter(tbl, name);
        };
        hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*,
                               ParameterHandle*, void*, void* ud) {
            static_cast<DbgCtx*>(ud)->common_called = true;
        };

        const float colour[4] = {-0.0f, 0.25f, 0.5f, 1.0f};
        DebugShader dbg{};
        init_debug_shader(dbg, 9u, colour, hooks);
        assert(dbg.base.vtable == kWsShaderDebugVtable);
        assert(dbg.vertex_shader == 0x9001u && dbg.pixel_shader == 0x9002u);
        assert(std::signbit(dbg.colour[0]));
        assert(dbg.colour[1] == 0.25f && dbg.colour[2] == 0.5f && dbg.colour[3] == 1.0f);
        assert_identity_4x4(dbg.transform);
        assert(dbg.world_view_projection == &kDbgHandles[0]);
        assert(dbg.diffuse == &kDbgHandles[1]);
        assert(dbg.texture_dims == &kDbgHandles[2]);
        assert(!ctx.common_called);
        assert((ctx.order == std::vector<std::pair<bool, std::string>>{
            {false, "matWorldViewProj"},
            {true, "diffuse"},
            {true, "g_vTextureDims"},
        }));
    }

    // 61. graphics_range_destroy_430.S: destroy_graphics_range_430 (VA 0x49d820)
    {
        struct RangeRefObj {
            GraphicsResourcePrefix prefix{};
            GraphicsReferenceBase base{};
        };
        struct RangeLog {
            std::vector<std::string> events;
            GraphicsResourceManagerShell storage{};
            std::int16_t handle_map[8]{};
            GraphicsResourceRecord records[8]{};
            bool fail_alloc = false;
            std::uint32_t expected_meta = kAnimationResourceMetadataVa;
        };

        auto make_vtable = []() -> const GraphicsReferenceVtable* {
            static const GraphicsReferenceVtable vt{
                [](GraphicsReferenceBase* self, std::uint32_t flags) -> void* {
                    assert(flags == 1u);
                    auto* log = static_cast<RangeLog*>(self->user_data);
                    log->events.push_back("destroy_ref");
                    return self;
                }
            };
            return &vt;
        };
        static const std::ptrdiff_t vb_offsets[2] = {
            0,
            static_cast<std::ptrdiff_t>(offsetof(RangeRefObj, base)) -
                static_cast<std::ptrdiff_t>(offsetof(RangeRefObj, prefix) +
                                            offsetof(GraphicsResourcePrefix, virtual_base_offsets))
        };

        RangeLog log{};
        log.handle_map[1] = 2;
        log.handle_map[3] = 5;
        log.records[2] = {10, 2u};
        log.records[5] = {20, 1u};

        GraphicsRangeDestroyHooks hooks{};
        hooks.user_data = &log;
        hooks.allocate_manager = [](std::size_t bytes, void* ud) -> GraphicsResourceManagerShell* {
            auto* l = static_cast<RangeLog*>(ud);
            assert(bytes == kGraphicsResourceManagerNativeBytes);
            l->events.push_back("alloc_mgr");
            if (l->fail_alloc) {
                return nullptr;
            }
            l->storage = GraphicsResourceManagerShell{};
            return &l->storage;
        };
        hooks.construct_manager = [](GraphicsResourceManagerShell& mgr,
                                     std::uint32_t meta,
                                     void* ud) {
            auto* l = static_cast<RangeLog*>(ud);
            assert(meta == l->expected_meta);
            assert(mgr.head_guard_word == kGraphicsResourceManagerGuardWord);
            assert(mgr.head_guard_byte == kGraphicsResourceManagerGuardByte);
            assert(mgr.tail_guard_word == 0u && mgr.tail_guard_byte == 0u);
            mgr.handle_to_dense = l->handle_map;
            mgr.records = l->records;
            l->events.push_back("ctor_mgr");
        };
        hooks.remove_handle = [](GraphicsResourceManagerShell& mgr,
                                 std::int32_t handle,
                                 void* ud) {
            auto* l = static_cast<RangeLog*>(ud);
            assert(mgr.tail_guard_word == kGraphicsResourceManagerGuardWord);
            assert(mgr.tail_guard_byte == kGraphicsResourceManagerGuardByte);
            l->events.push_back("remove:" + std::to_string(handle));
        };

        // Empty range must not touch or lazily allocate the manager.
        GraphicsResourceManagerShell* mgr = nullptr;
        GraphicsEntry entries[3]{};
        destroy_graphics_range_430(entries, entries, mgr, hooks);
        assert(mgr == nullptr && log.events.empty());

        RangeRefObj obj0{}, obj1{};
        obj0.prefix.virtual_base_offsets = vb_offsets;
        obj0.base.vtable = make_vtable();
        obj0.base.references = 1u;
        obj0.base.user_data = &log;

        obj1.prefix.virtual_base_offsets = vb_offsets;
        obj1.base.vtable = make_vtable();
        obj1.base.references = 2u;
        obj1.base.user_data = &log;

        // Entry 0: refs=1 (destroys), negative handle (-2 preserved, skips manager).
        entries[0] = {1u, static_cast<std::uint32_t>(-2), &obj0.prefix};
        // Entry 1: refs=2 (decrements to 1), handle 1 -> lazily creates manager, record refs 2->1.
        entries[1] = {0u, 1u, &obj1.prefix};
        // Entry 2: null resource, handle 3 -> record refs 1->0 triggers remove_handle(3).
        entries[2] = {0u, 3u, nullptr};

        destroy_graphics_range_430(entries, entries + 3, mgr, hooks);
        assert(mgr == &log.storage);
        assert(mgr->metadata_va == kAnimationResourceMetadataVa);
        assert(mgr->head_guard_word == 0x0100u && mgr->head_guard_byte == 0x5cu);
        assert(mgr->tail_guard_word == 0x0100u && mgr->tail_guard_byte == 0x5cu);
        assert(obj0.base.references == 0u && obj1.base.references == 1u);
        assert(entries[0].resource == &obj0.prefix); // resource pointer not cleared
        assert(entries[0].unknown == static_cast<std::uint32_t>(-2));
        assert(entries[1].unknown == 0xffffffffu);
        assert(entries[2].unknown == 0xffffffffu);
        assert(log.records[2].references == 1u);
        assert(log.records[5].references == 0u);
        assert((log.events == std::vector<std::string>{
            "destroy_ref", "alloc_mgr", "ctor_mgr", "remove:3"
        }));

        // Allocation failure stores null and still invalidates non-negative handle.
        log.events.clear();
        log.fail_alloc = true;
        GraphicsResourceManagerShell* null_mgr = nullptr;
        GraphicsEntry single{0u, 0u, nullptr};
        destroy_graphics_range_430(&single, &single + 1, null_mgr, hooks);
        assert(null_mgr == nullptr);
        assert(single.unknown == 0xffffffffu);
        assert((log.events == std::vector<std::string>{"alloc_mgr"}));
    }

    // 62. graphics_range_destroy_434.S: destroy_graphics_range_434 (VA 0x49d990)
    {
        struct ModelLog {
            std::vector<std::int32_t> removed;
            std::uint32_t seen_meta = 0;
            GraphicsResourceManagerShell storage{};
            std::int16_t handle_map[4]{0, 1, 2, 3};
            GraphicsResourceRecord records[4]{{0, 0u}, {0, 1u}, {0, 0u}, {0, 0u}};
        };
        ModelLog log{};
        GraphicsRangeDestroyHooks hooks{};
        hooks.user_data = &log;
        hooks.allocate_manager = [](std::size_t bytes, void* ud) -> GraphicsResourceManagerShell* {
            assert(bytes == 0x58u);
            return &static_cast<ModelLog*>(ud)->storage;
        };
        hooks.construct_manager = [](GraphicsResourceManagerShell& mgr,
                                     std::uint32_t meta,
                                     void* ud) {
            auto* l = static_cast<ModelLog*>(ud);
            l->seen_meta = meta;
            mgr.handle_to_dense = l->handle_map;
            mgr.records = l->records;
        };
        hooks.remove_handle = [](GraphicsResourceManagerShell&, std::int32_t handle, void* ud) {
            static_cast<ModelLog*>(ud)->removed.push_back(handle);
        };

        GraphicsResourceManagerShell* mgr = nullptr;
        // Handle 0 has refs==0 (wraps to 0xffffffff, must NOT call remove_handle);
        // Handle 1 has refs==1 (drops to 0, calls remove_handle(1)).
        GraphicsEntry entries[2]{{0u, 0u, nullptr}, {0u, 1u, nullptr}};
        destroy_graphics_range_434(entries, entries + 2, mgr, hooks);
        assert(mgr == &log.storage);
        assert(log.seen_meta == kModelResourceMetadataVa);
        assert(log.records[0].references == 0xffffffffu);
        assert(log.records[1].references == 0u);
        assert((log.removed == std::vector<std::int32_t>{1}));
        assert(entries[0].unknown == 0xffffffffu && entries[1].unknown == 0xffffffffu);
    }

    // 63. graphics_range_destroy_438.S: destroy_graphics_range_438 (VA 0x49d6b0)
    {
        struct TexLog {
            std::vector<std::int32_t> removed;
            std::uint32_t seen_meta = 0;
            GraphicsResourceManagerShell storage{};
            std::int16_t handle_map[3]{2, 0, 1};
            GraphicsResourceRecord records[3]{{0, 1u}, {0, 3u}, {0, 1u}};
        };
        TexLog log{};
        GraphicsRangeDestroyHooks hooks{};
        hooks.user_data = &log;
        hooks.allocate_manager = [](std::size_t, void* ud) -> GraphicsResourceManagerShell* {
            return &static_cast<TexLog*>(ud)->storage;
        };
        hooks.construct_manager = [](GraphicsResourceManagerShell& mgr,
                                     std::uint32_t meta,
                                     void* ud) {
            auto* l = static_cast<TexLog*>(ud);
            l->seen_meta = meta;
            mgr.handle_to_dense = l->handle_map;
            mgr.records = l->records;
        };
        hooks.remove_handle = [](GraphicsResourceManagerShell&, std::int32_t handle, void* ud) {
            static_cast<TexLog*>(ud)->removed.push_back(handle);
        };

        GraphicsResourceManagerShell* mgr = nullptr;
        GraphicsEntry entries[2]{{0u, 0u, nullptr}, {0u, 2u, nullptr}};
        destroy_graphics_range_438(entries, entries + 2, mgr, hooks);
        assert(mgr == &log.storage);
        assert(log.seen_meta == kTextureResourceMetadataVa);
        assert(log.records[2].references == 0u);
        assert(log.records[1].references == 2u);
        assert((log.removed == std::vector<std::int32_t>{0}));
        assert(entries[0].unknown == 0xffffffffu && entries[1].unknown == 0xffffffffu);
    }

    // 64-67. graphics_table_dispose_{42c,430,434,438}.S
    {
        struct TableLog {
            std::vector<std::string> events;
            GraphicsEntryTable** active_slot = nullptr;
            GraphicsEntryTable* expected_table = nullptr;
            GraphicsEntry* expected_begin = nullptr;
            std::uint32_t last_meta = 0;
            GraphicsResourceManagerShell mgr_storage{};
            std::int16_t handle_map[2]{0, 1};
            GraphicsResourceRecord records[2]{{0, 1u}, {0, 1u}};
        };

        auto make_table_hooks = [](TableLog& log) {
            GraphicsTableDisposeHooks h{};
            h.user_data = &log;
            h.delete_storage = [](void* ptr, void* ud) {
                auto* l = static_cast<TableLog*>(ud);
                assert(*l->active_slot == l->expected_table);
                if (ptr == l->expected_begin) {
                    assert(l->expected_table->begin == l->expected_begin);
                    l->events.push_back("del_storage");
                } else if (ptr == l->expected_table) {
                    l->events.push_back("del_table");
                } else {
                    l->events.push_back("del_other");
                }
            };
            h.range_hooks.user_data = &log;
            h.range_hooks.allocate_manager = [](std::size_t, void* ud) -> GraphicsResourceManagerShell* {
                auto* l = static_cast<TableLog*>(ud);
                l->events.push_back("alloc_mgr");
                return &l->mgr_storage;
            };
            h.range_hooks.construct_manager = [](GraphicsResourceManagerShell& mgr,
                                                 std::uint32_t meta,
                                                 void* ud) {
                auto* l = static_cast<TableLog*>(ud);
                l->last_meta = meta;
                mgr.handle_to_dense = l->handle_map;
                mgr.records = l->records;
                l->events.push_back("ctor_mgr");
            };
            h.range_hooks.remove_handle = [](GraphicsResourceManagerShell&,
                                             std::int32_t handle,
                                             void* ud) {
                static_cast<TableLog*>(ud)->events.push_back("rm:" + std::to_string(handle));
            };
            return h;
        };

        // 64. dispose_graphics_table_42c: null slot, null-begin table, populated table (uses 434/model meta)
        {
            TableLog log{};
            GraphicsEntryTable* slot = nullptr;
            GraphicsResourceManagerShell* mgr = nullptr;
            log.active_slot = &slot;
            auto hooks = make_table_hooks(log);

            dispose_graphics_table_42c(slot, mgr, hooks);
            assert(slot == nullptr && log.events.empty());

            // Table with begin == nullptr skips range destroy & preserves end/capacity.
            GraphicsEntry sentinel{};
            GraphicsEntryTable empty_table{nullptr, &sentinel, &sentinel + 1};
            slot = &empty_table;
            log.expected_table = &empty_table;
            dispose_graphics_table_42c(slot, mgr, hooks);
            assert(slot == nullptr);
            assert(empty_table.end == &sentinel && empty_table.capacity == &sentinel + 1);
            assert((log.events == std::vector<std::string>{"del_table"}));

            // Populated table runs destroy_graphics_range_434 (0x49d990 -> model meta), deletes storage & table.
            log.events.clear();
            GraphicsEntry buf[1]{{0u, 0u, nullptr}};
            GraphicsEntryTable populated{buf, buf + 1, buf + 1};
            slot = &populated;
            log.expected_table = &populated;
            log.expected_begin = buf;
            dispose_graphics_table_42c(slot, mgr, hooks);
            assert(slot == nullptr);
            assert(populated.begin == nullptr && populated.end == nullptr &&
                   populated.capacity == nullptr);
            assert(log.last_meta == kModelResourceMetadataVa);
            assert((log.events == std::vector<std::string>{
                "alloc_mgr", "ctor_mgr", "rm:0", "del_storage", "del_table"
            }));
        }

        // 65. dispose_graphics_table_430: uses animation metadata (0x49d820) + custom destroy_range override
        {
            TableLog log{};
            GraphicsEntry buf[1]{{0u, 0u, nullptr}};
            GraphicsEntryTable table{buf, buf + 1, buf + 1};
            GraphicsEntryTable* slot = &table;
            GraphicsResourceManagerShell* mgr = nullptr;
            log.active_slot = &slot;
            log.expected_table = &table;
            log.expected_begin = buf;
            auto hooks = make_table_hooks(log);
            dispose_graphics_table_430(slot, mgr, hooks);
            assert(slot == nullptr && log.last_meta == kAnimationResourceMetadataVa);
            assert((log.events == std::vector<std::string>{
                "alloc_mgr", "ctor_mgr", "rm:0", "del_storage", "del_table"
            }));

            // Custom destroy_range + delete_table hooks.
            log.events.clear();
            table = {buf, buf + 1, buf + 1};
            slot = &table;
            hooks.destroy_range = [](GraphicsEntry* b, GraphicsEntry* e, void* ud) {
                assert(e == b + 1);
                static_cast<TableLog*>(ud)->events.push_back("custom_range");
            };
            hooks.delete_table = [](GraphicsEntryTable* t, void* ud) {
                auto* l = static_cast<TableLog*>(ud);
                assert(t == l->expected_table);
                l->events.push_back("custom_del_table");
            };
            dispose_graphics_table_430(slot, mgr, hooks);
            assert(slot == nullptr);
            assert((log.events == std::vector<std::string>{
                "custom_range", "del_storage", "custom_del_table"
            }));
        }

        // 66. dispose_graphics_table_434: uses model metadata (0x49d990)
        {
            TableLog log{};
            GraphicsEntry buf[1]{{0u, 1u, nullptr}};
            GraphicsEntryTable table{buf, buf + 1, buf + 1};
            GraphicsEntryTable* slot = &table;
            GraphicsResourceManagerShell* mgr = nullptr;
            log.active_slot = &slot;
            log.expected_table = &table;
            log.expected_begin = buf;
            auto hooks = make_table_hooks(log);
            dispose_graphics_table_434(slot, mgr, hooks);
            assert(slot == nullptr && log.last_meta == kModelResourceMetadataVa);
            assert((log.events == std::vector<std::string>{
                "alloc_mgr", "ctor_mgr", "rm:1", "del_storage", "del_table"
            }));
        }

        // 67. dispose_graphics_table_438: uses texture metadata (0x49d6b0)
        {
            TableLog log{};
            GraphicsEntry buf[1]{{0u, 0u, nullptr}};
            GraphicsEntryTable table{buf, buf + 1, buf + 1};
            GraphicsEntryTable* slot = &table;
            GraphicsResourceManagerShell* mgr = nullptr;
            log.active_slot = &slot;
            log.expected_table = &table;
            log.expected_begin = buf;
            auto hooks = make_table_hooks(log);
            dispose_graphics_table_438(slot, mgr, hooks);
            assert(slot == nullptr && log.last_meta == kTextureResourceMetadataVa);
            assert((log.events == std::vector<std::string>{
                "alloc_mgr", "ctor_mgr", "rm:0", "del_storage", "del_table"
            }));
        }
    }

    // 68. shutdown_buffer_records_destroy.S: destroy_shutdown_buffer_records (VA 0x49fbd0)
    {
        int s0[2]{}, s1 = 0, s2[2]{}, s_end = 0;
        ShutdownBufferRecords recs{};
        recs.records[0] = {s0, s0 + 1, s0 + 2};
        recs.records[1] = {nullptr, &s1, &s_end}; // null begin: skipped, end/cap preserved
        recs.records[2] = {s2, s2 + 1, s2 + 2};

        struct BufLog {
            std::vector<void*> deleted;
            ShutdownBufferRecords* recs = nullptr;
        } log{{}, &recs};
        ShutdownBufferRecordsHooks hooks{};
        hooks.user_data = &log;
        hooks.delete_storage = [](void* ptr, void* ud) {
            auto* l = static_cast<BufLog*>(ud);
            // Deleting record 2 must still see record 2 pointers populated and record 0 intact.
            if (l->deleted.empty()) {
                assert(l->recs->records[2].begin == ptr);
                assert(l->recs->records[0].begin != nullptr);
            } else {
                assert(l->recs->records[2].begin == nullptr);
                assert(l->recs->records[0].begin == ptr);
            }
            l->deleted.push_back(ptr);
        };

        destroy_shutdown_buffer_records(recs, hooks);
        assert((log.deleted == std::vector<void*>{s2, s0}));
        assert(recs.records[2].begin == nullptr && recs.records[2].end == nullptr &&
               recs.records[2].capacity == nullptr);
        assert(recs.records[1].begin == nullptr && recs.records[1].end == &s1 &&
               recs.records[1].capacity == &s_end);
        assert(recs.records[0].begin == nullptr && recs.records[0].end == nullptr &&
               recs.records[0].capacity == nullptr);
    }

    // 69. window_handles_cleanup.S: cleanup_window_handles (VA 0x48c690)
    {
        struct WinCleanLog {
            std::vector<std::string> events;
            WindowState* win = nullptr;
        };
        WindowState win{};
        win.instance = 0x400000u;
        win.primary_window = 0x1111u;
        win.secondary_window = 0x2222u;
        win.horizontal_offset = 123u;
        win.vertical_offset = 456u;

        WinCleanLog log{{}, &win};
        WindowCleanupHooks hooks{};
        hooks.user_data = &log;
        hooks.destroy_window = [](std::uint32_t hwnd, void* ud) -> std::int32_t {
            auto* l = static_cast<WinCleanLog*>(ud);
            if (hwnd == 0x2222u) {
                // Primary must already be cleared before secondary is destroyed.
                assert(l->win->primary_window == 0u);
            }
            l->events.push_back("destroy:" + std::to_string(hwnd));
            return 0; // Return failure to confirm slots are still cleared.
        };
        hooks.unregister_class = [](const char16_t* name,
                                    std::uint32_t inst,
                                    void* ud) -> std::int32_t {
            auto* l = static_cast<WinCleanLog*>(ud);
            assert(std::char_traits<char16_t>::compare(name, kWindowClassName, 19) == 0);
            assert(l->win->primary_window == 0u && l->win->secondary_window == 0u);
            l->events.push_back("unregister:" + std::to_string(inst));
            return 1;
        };

        cleanup_window_handles(win, hooks);
        assert(win.primary_window == 0u && win.secondary_window == 0u && win.instance == 0u);
        assert(win.horizontal_offset == 123u && win.vertical_offset == 456u);
        assert((log.events == std::vector<std::string>{
            "destroy:4369", "destroy:8738", "unregister:4194304"
        }));

        // Zero slots skip all callbacks.
        log.events.clear();
        cleanup_window_handles(win, hooks);
        assert(log.events.empty());
    }

    // 70. graphics_shutdown.S: shutdown_graphics (VA 0x4a08e0)
    {
        struct ShutdownLog {
            std::vector<std::string> events;
            GraphicsShutdownState* state = nullptr;
            GraphicsShutdownGlobals* globals = nullptr;
            GraphicsOwnedObject obj_d10{};
            GraphicsOwnedObject obj_d04{};
            GraphicsOwnedObject obj_d00{};
            GraphicsOwnedObject obj_d0c{};
            GraphicsOwnedObject obj_d04_replaced{};
            ShutdownBufferRecords buf_recs{};
            GraphicsEntryTableSlot lazy_434_slot{};
            GraphicsEntryTable table_42c{};
            GraphicsEntryTable table_430{};
            GraphicsEntryTable table_438{};
            GraphicsShutdownVector vec_d18{};
            WindowState window{};
            ComResource com_3a0{};
            ComResource scratch_vb{};
            ComResource scratch_ib{};
            ComResource dev_res{};
            int buf_mem0 = 0;
            int buf_mem2 = 0;
            int vec_mem = 0;
        };

        GraphicsShutdownState state{};
        GraphicsShutdownGlobals globals{};
        ShutdownLog log{};
        log.state = &state;
        log.globals = &globals;

        static const ComResourceVtable kTrackedComVt{
            [](ComResource* self) -> std::uint32_t {
                auto* l = static_cast<ShutdownLog*>(self->user_data);
                if (self == &l->com_3a0) {
                    assert(l->state->flushing_414 == 1u);
                    l->events.push_back("com_3a0_release");
                } else if (self == &l->scratch_ib) {
                    l->events.push_back("scratch_ib_release");
                } else if (self == &l->scratch_vb) {
                    l->events.push_back("scratch_vb_release");
                } else if (self == &l->dev_res) {
                    assert(l->state->flushing_414 == 0u && l->state->resource_3a0 == nullptr);
                    l->events.push_back("device_destroy_res");
                }
                return 0u;
            },
            nullptr
        };
        log.com_3a0 = {&kTrackedComVt, &log};
        log.scratch_ib = {&kTrackedComVt, &log};
        log.scratch_vb = {&kTrackedComVt, &log};
        log.dev_res = {&kTrackedComVt, &log};

        // obj_d10 verifies shutting_down_50==1 and swaps shader_manager_bfcd04 to verify reload.
        log.obj_d10 = {
            [](GraphicsOwnedObject* self, std::uint32_t flags) {
                assert(flags == 1u);
                auto* l = static_cast<ShutdownLog*>(self->user_data);
                assert(l->state->shutting_down_50 == 1u);
                assert(l->globals->object_bfcd10 == &l->obj_d10);
                l->globals->shader_manager_bfcd04 = &l->obj_d04_replaced;
                l->events.push_back("dtor_bfcd10");
            },
            &log
        };
        log.obj_d04_replaced = {
            [](GraphicsOwnedObject* self, std::uint32_t flags) {
                assert(flags == 1u);
                auto* l = static_cast<ShutdownLog*>(self->user_data);
                assert(l->globals->object_bfcd10 == nullptr);
                assert(l->globals->shader_manager_bfcd04 == &l->obj_d04_replaced);
                l->events.push_back("dtor_bfcd04_replaced");
            },
            &log
        };
        log.obj_d00 = {
            [](GraphicsOwnedObject* self, std::uint32_t flags) {
                assert(flags == 1u);
                auto* l = static_cast<ShutdownLog*>(self->user_data);
                assert(l->globals->shutdown_buffers_bfcc70 == nullptr);
                l->events.push_back("dtor_bfcd00");
            },
            &log
        };
        log.obj_d0c = {
            [](GraphicsOwnedObject* self, std::uint32_t flags) {
                assert(flags == 1u);
                auto* l = static_cast<ShutdownLog*>(self->user_data);
                assert(l->globals->object_bfcd00 == nullptr);
                l->events.push_back("dtor_bfcd0c");
            },
            &log
        };

        log.buf_recs.records[0] = {&log.buf_mem0, &log.buf_mem0 + 1, &log.buf_mem0 + 1};
        log.buf_recs.records[2] = {&log.buf_mem2, &log.buf_mem2 + 1, &log.buf_mem2 + 1};
        log.vec_d18 = {&log.vec_mem, &log.vec_mem + 1, &log.vec_mem + 1};
        log.window.instance = 0x500000u;
        log.window.primary_window = 0x10u;
        log.window.secondary_window = 0x20u;

        globals.object_bfcd10 = &log.obj_d10;
        globals.shader_manager_bfcd04 = &log.obj_d04;
        globals.shutdown_buffers_bfcc70 = &log.buf_recs;
        globals.object_bfcd00 = &log.obj_d00;
        globals.object_bfcd0c = &log.obj_d0c;
        globals.table_42c = &log.table_42c;
        globals.table_430 = &log.table_430;
        globals.table_434 = nullptr; // forces lazy 16-byte allocation
        globals.table_438 = &log.table_438;
        globals.vector_bfcd18 = &log.vec_d18;
        globals.window_bfcc28 = &log.window;

        state.shutting_down_50 = 0u;
        state.scratch_buffer_214.index_buffer = &log.scratch_ib;
        state.scratch_buffer_214.vertex_buffer = &log.scratch_vb;
        state.resource_3a0 = &log.com_3a0;
        state.device_resources.resource_290 = &log.dev_res;
        state.handles_458[0] = 100u;
        state.handles_458[1] = 0u;   // zero handle is still passed to CloseHandle
        state.handles_458[2] = 200u;
        state.handles_458[3] = 300u;
        state.initialized_ba0 = 1u;

        GraphicsShutdownHooks hooks{};
        hooks.user_data = &log;
        hooks.allocate_table = [](std::size_t bytes, void* ud) -> GraphicsEntryTableSlot* {
            assert(bytes == kGraphicsEntryTableNativeBytes);
            auto* l = static_cast<ShutdownLog*>(ud);
            l->lazy_434_slot.reserved_0c = 0xdeadbeefu;
            l->events.push_back("alloc_table_434");
            return &l->lazy_434_slot;
        };
        hooks.release_all_entries = [](GraphicsEntryTable& tbl, void* ud) {
            auto* l = static_cast<ShutdownLog*>(ud);
            if (&tbl == &l->lazy_434_slot.table) {
                assert(l->lazy_434_slot.reserved_0c == 0u);
                l->events.push_back("release_all_434");
            } else if (&tbl == &l->table_438) {
                l->events.push_back("release_all_438");
            }
        };
        hooks.delete_storage = [](void* ptr, void* ud) {
            auto* l = static_cast<ShutdownLog*>(ud);
            if (ptr == &l->buf_mem2) l->events.push_back("del_buf2");
            else if (ptr == &l->buf_mem0) l->events.push_back("del_buf0");
            else if (ptr == &l->buf_recs) l->events.push_back("del_buf_recs");
            else if (ptr == &l->table_42c) l->events.push_back("del_t42c");
            else if (ptr == &l->lazy_434_slot.table) l->events.push_back("del_t434");
            else if (ptr == &l->table_438) l->events.push_back("del_t438");
            else if (ptr == &l->table_430) l->events.push_back("del_t430");
            else if (ptr == &l->vec_mem) l->events.push_back("del_vec_mem");
            else if (ptr == &l->vec_d18) l->events.push_back("del_vec_d18");
            else l->events.push_back("del_unknown");
        };
        hooks.flush_resources = [](GraphicsShutdownState& st, void* ud) {
            assert(st.flushing_414 == 1u);
            static_cast<ShutdownLog*>(ud)->events.push_back("flush_resources");
        };
        hooks.window_cleanup_hooks.user_data = &log;
        hooks.window_cleanup_hooks.destroy_window = [](std::uint32_t hwnd, void* ud) -> std::int32_t {
            static_cast<ShutdownLog*>(ud)->events.push_back("win_destroy:" + std::to_string(hwnd));
            return 1;
        };
        hooks.window_cleanup_hooks.unregister_class = [](const char16_t*,
                                                         std::uint32_t inst,
                                                         void* ud) -> std::int32_t {
            static_cast<ShutdownLog*>(ud)->events.push_back("win_unreg:" + std::to_string(inst));
            return 1;
        };
        hooks.close_handle = [](std::uint32_t h, void* ud) -> std::int32_t {
            auto* l = static_cast<ShutdownLog*>(ud);
            if (h == 200u) {
                // Mutate handles_458[0] during CloseHandle(handles[2]) to verify load-after-first-close.
                assert(l->state->handles_458[2] == 200u);
                l->state->handles_458[0] = 101u;
            }
            l->events.push_back("close:" + std::to_string(h));
            return 1;
        };

        shutdown_graphics(state, globals, hooks);

        assert(state.shutting_down_50 == 1u);
        assert(state.flushing_414 == 0u);
        assert(state.resource_3a0 == nullptr);
        assert(state.initialized_ba0 == 0u);
        for (std::uint32_t h : state.handles_458) assert(h == 0u);
        assert(globals.object_bfcd10 == nullptr);
        assert(globals.shader_manager_bfcd04 == nullptr);
        assert(globals.shutdown_buffers_bfcc70 == nullptr);
        assert(globals.object_bfcd00 == nullptr);
        assert(globals.object_bfcd0c == nullptr);
        assert(globals.table_42c == nullptr && globals.table_430 == nullptr &&
               globals.table_434 == nullptr && globals.table_438 == nullptr);
        assert(globals.vector_bfcd18 == nullptr);
        assert(log.vec_d18.begin == nullptr && log.vec_d18.end == nullptr &&
               log.vec_d18.capacity == nullptr);
        assert(log.window.primary_window == 0u && log.window.secondary_window == 0u &&
               log.window.instance == 0u);

        const std::vector<std::string> expected_events = {
            "dtor_bfcd10",
            "dtor_bfcd04_replaced",
            "del_buf2",
            "del_buf0",
            "del_buf_recs",
            "dtor_bfcd00",
            "dtor_bfcd0c",
            "alloc_table_434",
            "release_all_434",
            "release_all_438",
            "del_t42c",
            "del_t434",
            "del_t438",
            "del_t430",
            "scratch_ib_release",
            "scratch_vb_release",
            "del_vec_mem",
            "del_vec_d18",
            "flush_resources",
            "com_3a0_release",
            "device_destroy_res",
            "win_destroy:16",
            "win_destroy:32",
            "win_unreg:5242880",
            "close:200",
            "close:101",
            "close:300",
            "close:0",
        };
        assert(log.events == expected_events);
    }

    // 71. apply_window_mode (Decomp/native/window_mode.S).
    {
        struct ModeLog {
            std::vector<std::string> events;
            WindowRect adjust_delta{-8, -31, 8, 8};
            MonitorInfo monitor_info{};
            std::int32_t get_monitor_ok = 1;
            std::uint32_t last_style = 0;
            std::int32_t last_x = 0, last_y = 0, last_cx = 0, last_cy = 0;
            std::uint32_t last_flags = 0;
        } log;
        log.monitor_info.rc_work = {0, 0, 1920, 1040};

        WindowModeHooks hooks{};
        hooks.user_data = &log;
        hooks.set_window_long = [](std::uint32_t hwnd, std::int32_t idx, std::uint32_t val, void* ud) -> std::int32_t {
            auto* l = static_cast<ModeLog*>(ud);
            assert(hwnd == 0x55u && idx == kWindowLongStyleIndex);
            l->last_style = val;
            l->events.push_back("set_long");
            return 0;
        };
        hooks.adjust_window_rect = [](WindowRect* r, std::uint32_t style, std::int32_t has_menu, void* ud) -> std::int32_t {
            auto* l = static_cast<ModeLog*>(ud);
            assert(has_menu == 0);
            if (style == kWindowStyleOverlappedWindow) {
                r->left += l->adjust_delta.left;
                r->top += l->adjust_delta.top;
                r->right += l->adjust_delta.right;
                r->bottom += l->adjust_delta.bottom;
            }
            l->events.push_back("adjust");
            return 1;
        };
        hooks.monitor_from_point = [](std::int32_t x, std::int32_t y, std::uint32_t flags, void* ud) -> std::uint32_t {
            auto* l = static_cast<ModeLog*>(ud);
            assert(flags == kMonitorDefaultToNearest);
            l->events.push_back("mon:" + std::to_string(x) + "," + std::to_string(y));
            return 0x77u;
        };
        hooks.get_monitor_info = [](std::uint32_t mon, MonitorInfo* out, void* ud) -> std::int32_t {
            auto* l = static_cast<ModeLog*>(ud);
            assert(mon == 0x77u && out->cb_size == kMonitorInfoSize);
            l->events.push_back("get_mon");
            if (l->get_monitor_ok != 0) {
                *out = l->monitor_info;
                out->cb_size = kMonitorInfoSize;
            }
            return l->get_monitor_ok;
        };
        hooks.set_window_pos = [](std::uint32_t hwnd, std::int32_t after,
                                  std::int32_t x, std::int32_t y,
                                  std::int32_t cx, std::int32_t cy,
                                  std::uint32_t flags, void* ud) -> std::int32_t {
            auto* l = static_cast<ModeLog*>(ud);
            assert(hwnd == 0x55u && after == kWindowPosInsertNoTopMost);
            l->last_x = x;
            l->last_y = y;
            l->last_cx = cx;
            l->last_cy = cy;
            l->last_flags = flags;
            l->events.push_back("set_pos");
            return 1;
        };

        // Fullscreen mode: skips monitor queries, uses WS_POPUP and flags 0x62.
        WindowModeState win{0x55u, 100, 120, 0u};
        apply_window_mode(win, 1920, 1080, 1u, hooks);
        assert(win.fullscreen == 1u);
        assert(win.pos_x == 100 && win.pos_y == 120);
        assert(log.last_style == kWindowStylePopup);
        assert(log.last_x == 0 && log.last_y == 0 && log.last_cx == 1920 && log.last_cy == 1080);
        assert(log.last_flags == kWindowPosFlagsFullscreen);
        assert((log.events == std::vector<std::string>{"set_long", "adjust", "set_pos"}));

        // Windowed mode fitting inside monitor work area.
        log.events.clear();
        apply_window_mode(win, 1280, 720, 0u, hooks);
        assert(win.fullscreen == 0u);
        assert(win.pos_x == 100 && win.pos_y == 120);
        assert(log.last_style == kWindowStyleOverlappedWindow);
        assert(log.last_cx == 1296 && log.last_cy == 759);
        assert(log.last_flags == kWindowPosFlagsWindowed);
        assert((log.events == std::vector<std::string>{"set_long", "adjust", "mon:100,120", "get_mon", "set_pos"}));

        // Windowed mode overflowing right/bottom clamps to work_right - adj_w / work_bottom - adj_h.
        win.pos_x = 1500;
        win.pos_y = 800;
        apply_window_mode(win, 1280, 720, 0u, hooks);
        assert(win.pos_x == 1920 - 1296);
        assert(win.pos_y == 1040 - 759);
        assert(log.last_x == win.pos_x && log.last_y == win.pos_y);

        // Window larger than work area clamps negative result to 0.
        win.pos_x = 50;
        win.pos_y = 50;
        apply_window_mode(win, 2500, 1500, 0u, hooks);
        assert(win.pos_x == 0 && win.pos_y == 0);

        // GetMonitorInfo failure preserves coordinates.
        log.get_monitor_ok = 0;
        win.pos_x = 1800;
        win.pos_y = 900;
        apply_window_mode(win, 1280, 720, 0u, hooks);
        assert(win.pos_x == 1800 && win.pos_y == 900);
    }

    // 72. dispatch_window_message (Decomp/native/window_dispatch.S, VA 0x48c6e0).
    {
        struct DispatchLog {
            void* stored_obj = nullptr;
            int set_calls = 0;
            int get_calls = 0;
            int obj_calls = 0;
            int def_calls = 0;
            void* last_obj = nullptr;
        } log;

        WindowDispatchHooks hooks{};
        hooks.user_data = &log;
        hooks.set_window_user_data = [](std::uint32_t hwnd, std::int32_t idx, void* obj, void* ud) -> std::intptr_t {
            auto* l = static_cast<DispatchLog*>(ud);
            assert(hwnd == 0x99u && idx == kWindowLongUserDataIndex);
            l->stored_obj = obj;
            ++l->set_calls;
            return 0;
        };
        hooks.get_window_user_data = [](std::uint32_t hwnd, std::int32_t idx, void* ud) -> void* {
            auto* l = static_cast<DispatchLog*>(ud);
            assert(hwnd == 0x99u && idx == kWindowLongUserDataIndex);
            ++l->get_calls;
            return l->stored_obj;
        };
        hooks.object_handler = [](void* obj, std::uint32_t, std::uint32_t msg,
                                  std::uintptr_t wp, std::uintptr_t, void* ud) -> std::intptr_t {
            auto* l = static_cast<DispatchLog*>(ud);
            l->last_obj = obj;
            ++l->obj_calls;
            return static_cast<std::intptr_t>(msg + wp + 1u);
        };
        hooks.def_window_proc = [](std::uint32_t, std::uint32_t msg,
                                   std::uintptr_t wp, std::uintptr_t, void* ud) -> std::intptr_t {
            auto* l = static_cast<DispatchLog*>(ud);
            ++l->def_calls;
            return static_cast<std::intptr_t>(msg + wp + 100u);
        };

        // Before WM_NCCREATE: user data is null -> DefWindowProc.
        assert(dispatch_window_message(0x99u, 0x05u, 7u, 0u, hooks) == 112);
        assert(log.get_calls == 1 && log.def_calls == 1 && log.obj_calls == 0);

        // WM_NCCREATE binds lpCreateParams and dispatches to object_handler.
        int dummy_obj = 42;
        WindowCreateStruct cs{&dummy_obj};
        assert(dispatch_window_message(0x99u, kWindowMessageNcCreate, 2u,
                                       reinterpret_cast<std::uintptr_t>(&cs), hooks) ==
               static_cast<std::intptr_t>(kWindowMessageNcCreate + 3u));
        assert(log.set_calls == 1 && log.stored_obj == &dummy_obj &&
               log.obj_calls == 1 && log.last_obj == &dummy_obj);

        // Subsequent message uses GetWindowLong -> object_handler.
        assert(dispatch_window_message(0x99u, 0x10u, 3u, 0u, hooks) == 20);
        assert(log.get_calls == 2 && log.obj_calls == 2 && log.def_calls == 1);

        // WM_NCCREATE with null lpCreateParams still dispatches to object_handler (never DefWindowProc).
        WindowCreateStruct null_cs{nullptr};
        assert(dispatch_window_message(0x99u, kWindowMessageNcCreate, 0u,
                                       reinterpret_cast<std::uintptr_t>(&null_cs), hooks) ==
               static_cast<std::intptr_t>(kWindowMessageNcCreate + 1u));
        assert(log.set_calls == 2 && log.stored_obj == nullptr &&
               log.obj_calls == 3 && log.def_calls == 1);
    }

    // 73. remove_registered_graphics_listener (Decomp/native/remove_registered.S, VA 0x4a23c0).
    {
        struct LockLog {
            int enters = 0;
            int leaves = 0;
            void* last_lock = nullptr;
        } lock_log;
        GraphicsCriticalSectionHooks lock_hooks{};
        lock_hooks.user_data = &lock_log;
        lock_hooks.enter_lock = [](void* lk, void* ud) {
            auto* l = static_cast<LockLog*>(ud);
            l->last_lock = lk;
            ++l->enters;
        };
        lock_hooks.leave_lock = [](void* lk, void* ud) {
            auto* l = static_cast<LockLog*>(ud);
            assert(l->last_lock == lk);
            ++l->leaves;
        };

        int a = 1, b = 2, c = 3, d = 4;
        void* storage[5] = {&a, &b, &c, &b, nullptr};
        int lock_obj = 0;
        GraphicsRegisteredList list{storage, storage + 4, storage + 5, &lock_obj};

        // Remove missing item: unlocks cleanly and preserves vector.
        remove_registered_graphics_listener(list, &d, lock_hooks);
        assert(list.end - list.begin == 4);
        assert(lock_log.enters == 1 && lock_log.leaves == 1);

        // Remove first occurrence of &b; second &b remains.
        remove_registered_graphics_listener(list, &b, lock_hooks);
        assert(list.end - list.begin == 3);
        assert(storage[0] == &a && storage[1] == &c && storage[2] == &b);

        // Remove last element (&b) and first element (&a).
        remove_registered_graphics_listener(list, &b, lock_hooks);
        assert(list.end - list.begin == 2 && storage[0] == &a && storage[1] == &c);
        remove_registered_graphics_listener(list, &a, lock_hooks);
        assert(list.end - list.begin == 1 && storage[0] == &c);
        remove_registered_graphics_listener(list, &c, lock_hooks);
        assert(list.end == list.begin);

        // Empty list still enters/leaves lock cleanly.
        remove_registered_graphics_listener(list, &c, lock_hooks);
        assert(lock_log.enters == 6 && lock_log.leaves == 6);
    }

    // 74 & 75. save_graphics_settings & load_graphics_settings (save_graphics.S / load_graphics.S).
    {
        struct MockSaveState {
            bool file_exists = false;
            bool create_ok = true;
            bool open_ok = true;
            bool read_ok = true;
            bool write_ok = true;
            std::uint32_t read_override_len = kGraphicsConfigRecordBytes;
            std::uint8_t file_bytes[kGraphicsConfigRecordBytes]{};
            std::vector<std::string> ops;
        } mock_save;

        const GraphicsSaveDeviceVtable save_vt{
            [](GraphicsSaveDevice* s, const char* path) -> bool {
                auto* m = static_cast<MockSaveState*>(s->user_data);
                assert(std::string(path) == kGraphicsConfigFilename);
                m->ops.push_back("exists");
                return m->file_exists;
            },
            [](GraphicsSaveDevice* s, const char* path, std::uint32_t sz) -> bool {
                auto* m = static_cast<MockSaveState*>(s->user_data);
                assert(std::string(path) == kGraphicsConfigFilename && sz == kGraphicsConfigRecordBytes);
                m->ops.push_back("create");
                if (m->create_ok) {
                    m->file_exists = true;
                }
                return m->create_ok;
            },
            [](GraphicsSaveDevice* s, const char* path, std::uint32_t mode) -> bool {
                auto* m = static_cast<MockSaveState*>(s->user_data);
                assert(std::string(path) == kGraphicsConfigFilename);
                m->ops.push_back("open:" + std::to_string(mode));
                return m->open_ok;
            },
            [](GraphicsSaveDevice* s) {
                static_cast<MockSaveState*>(s->user_data)->ops.push_back("close");
            },
            [](GraphicsSaveDevice* s, const char* path) -> bool {
                auto* m = static_cast<MockSaveState*>(s->user_data);
                assert(std::string(path) == kGraphicsConfigFilename);
                m->ops.push_back("remove");
                m->file_exists = false;
                return true;
            },
            [](GraphicsSaveDevice* s, std::uint32_t off, void* buf,
               std::uint32_t sz, std::uint32_t* out_read) -> bool {
                auto* m = static_cast<MockSaveState*>(s->user_data);
                assert(off == 0u && sz == kGraphicsConfigRecordBytes);
                m->ops.push_back("read");
                if (!m->read_ok) {
                    return false;
                }
                std::memcpy(buf, m->file_bytes, kGraphicsConfigRecordBytes);
                *out_read = m->read_override_len;
                return true;
            },
            [](GraphicsSaveDevice* s, std::uint32_t off, const void* buf,
               std::uint32_t sz) -> bool {
                auto* m = static_cast<MockSaveState*>(s->user_data);
                assert(off == 0u && sz == kGraphicsConfigRecordBytes);
                m->ops.push_back("write");
                if (!m->write_ok) {
                    return false;
                }
                std::memcpy(m->file_bytes, buf, kGraphicsConfigRecordBytes);
                return true;
            },
        };

        GraphicsSaveDevice dev{&save_vt, &mock_save};
        GraphicsSaveDevice other_dev{&save_vt, nullptr};
        GraphicsSaveDevice* active = &other_dev;

        GraphicsConfigState saved{};
        saved.backbuffer_width_1b8 = 1920u;
        saved.backbuffer_height_1bc = 1080u;
        saved.windowed_1d8 = 0u; // fullscreen bit = 1
        saved.flag_4ba = 1u;     // bit 1
        saved.flag_a5d = 1u;     // bit 2
        saved.field_9a4 = 0x12345678u;
        saved.aux_field_260 = 0x9abcdef0u;
        saved.resource_scale_40 = 1.5f;
        for (std::uint32_t i = 0; i < 12; ++i) {
            saved.channels_a2c[i] = 10u + i * 17u;
        }

        // Save creates missing file, writes 36 bytes, closes, restores active save device.
        assert(save_graphics_settings(saved, &dev, active));
        assert(active == &other_dev);
        assert((mock_save.ops == std::vector<std::string>{"exists", "create", "open:2", "write", "close"}));

        // Load round-trip verifies all unpacked fields and active_save_device during hooks.
        struct LoadLog {
            std::uint16_t shift_key = 0;
            std::uint16_t ctrl_key = 0;
            std::uint32_t vp_w = 0, vp_h = 0;
            float resized_scale = 0.0f;
            bool resized_rollback = false;
            GraphicsSaveDevice** active_ptr = nullptr;
            GraphicsSaveDevice* expected_active = nullptr;
        } load_log;
        load_log.active_ptr = &active;
        load_log.expected_active = &dev;

        GraphicsLoadHooks load_hooks{};
        load_hooks.user_data = &load_log;
        load_hooks.get_async_key_state = [](std::int32_t vk, void* ud) -> std::uint16_t {
            auto* l = static_cast<LoadLog*>(ud);
            if (vk == kVirtualKeyShift) return l->shift_key;
            if (vk == kVirtualKeyControl) return l->ctrl_key;
            return 0u;
        };
        load_hooks.set_viewport_size = [](GraphicsConfigState& st, std::uint32_t w, std::uint32_t h, void* ud) {
            auto* l = static_cast<LoadLog*>(ud);
            assert(*l->active_ptr == l->expected_active);
            l->vp_w = w;
            l->vp_h = h;
            st.backbuffer_width_1b8 = w;
            st.backbuffer_height_1bc = h;
        };
        load_hooks.resize_resources = [](float scale, bool rollback, void* ud) {
            auto* l = static_cast<LoadLog*>(ud);
            assert(*l->active_ptr == l->expected_active);
            l->resized_scale = scale;
            l->resized_rollback = rollback;
        };

        // Shift+Ctrl held skips load completely.
        load_log.shift_key = 0x8000u;
        load_log.ctrl_key = 0x8000u;
        mock_save.ops.clear();
        GraphicsConfigState loaded{};
        assert(!load_graphics_settings(loaded, &dev, active, load_hooks));
        assert(mock_save.ops.empty() && active == &other_dev);

        // Shift-only still loads.
        load_log.ctrl_key = 0u;
        assert(load_graphics_settings(loaded, &dev, active, load_hooks));
        assert(active == &other_dev);
        assert(load_log.vp_w == 1920u && load_log.vp_h == 1080u);
        assert(loaded.fullscreen_4bf == 1u && loaded.flag_4ba == 1u && loaded.flag_a5d == 1u);
        assert(loaded.field_9a4 == 0x12345678u && loaded.aux_field_260 == 0x9abcdef0u);
        assert(load_log.resized_scale == 1.5f && load_log.resized_rollback);
        for (std::uint32_t i = 0; i < 12; ++i) {
            assert(loaded.channels_a2c[i] == saved.channels_a2c[i]);
        }

        // Short read closes, deletes graphics.dat, and restores active_save_device.
        mock_save.ops.clear();
        mock_save.read_override_len = 0x20u;
        assert(!load_graphics_settings(loaded, &dev, active, load_hooks));
        assert((mock_save.ops == std::vector<std::string>{"open:1", "read", "close", "remove"}));
        assert(active == &other_dev);

        // Dimension > 30000 deletes graphics.dat after close.
        mock_save.read_override_len = kGraphicsConfigRecordBytes;
        saved.backbuffer_width_1b8 = 30001u;
        mock_save.file_exists = true;
        assert(save_graphics_settings(saved, &dev, active));
        mock_save.ops.clear();
        assert(!load_graphics_settings(loaded, &dev, active, load_hooks));
        assert((mock_save.ops == std::vector<std::string>{"open:1", "read", "close", "remove"}));

        // Initial active == nullptr leaves active == &dev (matches original cmovne quirk).
        GraphicsSaveDevice* null_active = nullptr;
        saved.backbuffer_width_1b8 = 30000u;
        saved.backbuffer_height_1bc = 30000u;
        assert(save_graphics_settings(saved, &dev, null_active));
        assert(null_active == &dev);
        null_active = nullptr;
        load_log.active_ptr = &null_active;
        assert(load_graphics_settings(loaded, &dev, null_active, load_hooks));
        assert(null_active == &dev && load_log.vp_w == 30000u && load_log.vp_h == 30000u);
    }

    // 76. apply_graphics_command_line_options (Decomp/native/graphics_options.S, VA 0x4a27d0).
    {
        GraphicsCommandLineOptionsState opt{};
        apply_graphics_command_line_options(opt, "-fullscreen");
        assert(opt.fullscreen_4bf == 1u && opt.window_pos_x_20c == 0 && opt.window_pos_y_210 == 0);

        // "-windowpos" contains "-window" so final strstr("-window") clears fullscreen_4bf!
        apply_graphics_command_line_options(opt, "-fullscreen -windowpos 120,340 -extra");
        assert(opt.window_pos_x_20c == 120 && opt.window_pos_y_210 == 340);
        assert(opt.fullscreen_4bf == 0u);

        // Leading delimiter after "-windowpos" is erased; end-of-string terminates y.
        apply_graphics_command_line_options(opt, "-windowpos=-45,980");
        assert(opt.window_pos_x_20c == -45 && opt.window_pos_y_210 == 980);

        // Missing comma leaves coordinates unchanged.
        apply_graphics_command_line_options(opt, "-windowpos 999");
        assert(opt.window_pos_x_20c == -45 && opt.window_pos_y_210 == 980);

        // Null command line is a safe no-op.
        opt.fullscreen_4bf = 1u;
        apply_graphics_command_line_options(opt, nullptr);
        assert(opt.fullscreen_4bf == 1u);
    }

    // 77. format_graphics_error_code (Decomp/native/error_code_narrow_construct.S, VA 0x44f380).
    {
        assert(format_graphics_error_code(-1).empty());
        GraphicsErrorFormatHooks err_hooks{};
        err_hooks.lookup_error_text = [](std::int32_t code, void*) -> const char* {
            if (code == -1) return "D3DERR_OUTOFVIDEOMEMORY";
            if (code == -2) return "";
            return nullptr;
        };
        assert(format_graphics_error_code(-1, err_hooks) == "D3DERR_OUTOFVIDEOMEMORY");
        assert(format_graphics_error_code(-2, err_hooks).empty());
        assert(format_graphics_error_code(-3, err_hooks).empty());
    }

    // 78 & 79. create_colour_targets (colour_targets.S) and create_aux_target_b (aux_target_b.S).
    {
        struct TargetMock {
            int tex_calls = 0;
            int surf_calls = 0;
            int depth_calls = 0;
            int fail_tex_at = -1;
            int fail_surf_at = -1;
            bool fail_depth = false;
            std::uint32_t last_tex_fmt = 0;
            ComResource textures[4]{};
            ComResource surfaces[4]{};
            ComResource depth_surf{};
        } tm;

        const ComResourceVtable tex_vt{
            nullptr,
            [](ComResource* self, std::uint32_t level, ComResource** out_surf) -> std::int32_t {
                auto* m = static_cast<TargetMock*>(self->user_data);
                assert(level == 0u);
                const int idx = m->surf_calls++;
                if (idx == m->fail_surf_at) {
                    return -20;
                }
                *out_surf = &m->surfaces[idx];
                return 0;
            },
        };
        for (auto& t : tm.textures) {
            t.vtable = &tex_vt;
            t.user_data = &tm;
        }

        GraphicsDeviceVtable dev_vt{};
        dev_vt.create_texture = [](GraphicsDevice* self, std::uint32_t w, std::uint32_t h,
                                   std::uint32_t levels, std::uint32_t usage, std::uint32_t fmt,
                                   std::uint32_t pool, ComResource** out_tex, void* shared) -> std::int32_t {
            auto* m = static_cast<TargetMock*>(self->user_data);
            assert(w == 1280u && h == 720u && levels == 1u && usage == 1u && pool == 0u && shared == nullptr);
            m->last_tex_fmt = fmt;
            const int idx = m->tex_calls++;
            if (idx == m->fail_tex_at) {
                return -10;
            }
            *out_tex = &m->textures[idx];
            return 0;
        };
        dev_vt.create_depth_stencil_surface = [](GraphicsDevice* self, std::uint32_t w, std::uint32_t h,
                                                 std::uint32_t fmt, std::uint32_t ms, std::uint32_t msq,
                                                 std::uint32_t discard, ComResource** out_s,
                                                 void* shared) -> std::int32_t {
            auto* m = static_cast<TargetMock*>(self->user_data);
            assert(w == 1280u && h == 720u && fmt == 75u && ms == 0u && msq == 0u && discard == 1u && shared == nullptr);
            ++m->depth_calls;
            if (m->fail_depth) {
                return -30;
            }
            *out_s = &m->depth_surf;
            return 0;
        };
        GraphicsDevice dev{&dev_vt, &tm};

        GraphicsErrorFormatHooks err_hooks{};
        err_hooks.lookup_error_text = [](std::int32_t code, void*) -> const char* {
            if (code == -10) return "TEX_FAIL";
            if (code == -20) return "SURF_FAIL";
            if (code == -30) return "DEPTH_FAIL";
            return "UNKNOWN";
        };

        GraphicsRenderTargetsState rt{};
        rt.device_78 = &dev;
        rt.target_width_23c = 1280u;
        rt.target_height_240 = 720u;
        rt.colour_format_1f8 = 21u;
        rt.depth_format_1e0 = 75u;

        // Colour targets success.
        assert(create_colour_targets(rt, err_hooks));
        assert(rt.colour_textures_420[0] == &tm.textures[0]);
        assert(rt.colour_textures_420[1] == &tm.textures[1]);
        assert(rt.colour_surfaces_428[0] == &tm.surfaces[0]);
        assert(rt.colour_surfaces_428[1] == &tm.surfaces[1]);
        assert(rt.depth_surface_430 == &tm.depth_surf);
        assert(rt.error_54.empty());

        // Colour targets error paths (tex 0, surf 1, depth).
        tm.tex_calls = tm.surf_calls = tm.depth_calls = 0;
        tm.fail_tex_at = 0;
        assert(!create_colour_targets(rt, err_hooks));
        assert(rt.error_54 == "Failed to create colour target texture. Error: TEX_FAIL");

        tm.tex_calls = tm.surf_calls = tm.depth_calls = 0;
        tm.fail_tex_at = -1;
        tm.fail_surf_at = 1;
        assert(!create_colour_targets(rt, err_hooks));
        assert(rt.error_54 == "Failed to get colour target surface from texture. Error: SURF_FAIL");

        tm.tex_calls = tm.surf_calls = tm.depth_calls = 0;
        tm.fail_surf_at = -1;
        tm.fail_depth = true;
        assert(!create_colour_targets(rt, err_hooks));
        assert(rt.error_54 == "Failed to create depth stencil surface. Error: DEPTH_FAIL");

        // Aux target B disabled => no-op true.
        tm.tex_calls = tm.surf_calls = 0;
        rt.aux_b_enabled_a5f = 0u;
        assert(create_aux_target_b(rt, err_hooks));
        assert(tm.tex_calls == 0);

        // Aux target B enabled => success with format 0x15.
        rt.aux_b_enabled_a5f = 1u;
        assert(create_aux_target_b(rt, err_hooks));
        assert(tm.last_tex_fmt == kFormatA8R8G8B8);
        assert(rt.aux_b_texture_444 == &tm.textures[0] && rt.aux_b_surface_448 == &tm.surfaces[0]);

        // Aux target B error paths.
        tm.tex_calls = tm.surf_calls = 0;
        tm.fail_tex_at = 0;
        assert(!create_aux_target_b(rt, err_hooks));
        assert(rt.error_54 == "Failed to create effect target texture. Error: TEX_FAIL");

        tm.tex_calls = tm.surf_calls = 0;
        tm.fail_tex_at = -1;
        tm.fail_surf_at = 0;
        assert(!create_aux_target_b(rt, err_hooks));
        assert(rt.error_54 == "Failed to get effect target surface from texture. Error: SURF_FAIL");
    }

    // 80. restore_graphics_device (Decomp/native/device_restore.S, VA 0x4a6560).
    {
        struct RestoreLog {
            std::vector<std::string> events;
            bool mgr_ok = true;
            bool l0_ok = true;
            bool l1_ok = true;
            bool colour_ok = true;
            bool effect_ok = true;
            bool aux_a_ok = true;
            bool aux_b_ok = true;
            std::int32_t scratch_hr = 0;
        } rlog;

        const GraphicsRestorableVtable mgr_vt{[](GraphicsRestorable* s) -> bool {
            auto* l = static_cast<RestoreLog*>(s->user_data);
            l->events.push_back("mgr");
            return l->mgr_ok;
        }};
        const GraphicsRestorableVtable l0_vt{[](GraphicsRestorable* s) -> bool {
            auto* l = static_cast<RestoreLog*>(s->user_data);
            l->events.push_back("l0");
            return l->l0_ok;
        }};
        const GraphicsRestorableVtable l1_vt{[](GraphicsRestorable* s) -> bool {
            auto* l = static_cast<RestoreLog*>(s->user_data);
            l->events.push_back("l1");
            return l->l1_ok;
        }};

        GraphicsRestorable mgr{&mgr_vt, &rlog};
        GraphicsRestorable l0{&l0_vt, &rlog};
        GraphicsRestorable l1{&l1_vt, &rlog};
        GraphicsRestorable* reg[2] = {&l0, &l1};

        GraphicsDeviceRestoreState st{};
        st.device_flag_7c = 1u;
        st.flag_9e = 3u; // bit 0 = 1
        st.device_lost_a74 = 1u;
        st.registered_begin_a78 = reg;
        st.registered_end_a7c = reg + 2;
        st.manager_bfcd0c = &mgr;

        GraphicsDeviceRestoreHooks hooks{};
        hooks.user_data = &rlog;
        hooks.lock_hooks.user_data = &rlog;
        hooks.lock_hooks.enter_lock = [](void*, void* ud) {
            static_cast<RestoreLog*>(ud)->events.push_back("lock");
        };
        hooks.lock_hooks.leave_lock = [](void*, void* ud) {
            static_cast<RestoreLog*>(ud)->events.push_back("unlock");
        };
        hooks.create_queries = [](GraphicsDeviceRestoreState&, void* ud) {
            static_cast<RestoreLog*>(ud)->events.push_back("queries");
        };
        hooks.create_colour_targets_hook = [](GraphicsDeviceRestoreState&, void* ud) -> bool {
            auto* l = static_cast<RestoreLog*>(ud);
            l->events.push_back("colour");
            return l->colour_ok;
        };
        hooks.create_effect_target = [](GraphicsDeviceRestoreState&, void* ud) -> bool {
            auto* l = static_cast<RestoreLog*>(ud);
            l->events.push_back("effect");
            return l->effect_ok;
        };
        hooks.create_aux_target_a = [](GraphicsDeviceRestoreState&, void* ud) -> bool {
            auto* l = static_cast<RestoreLog*>(ud);
            l->events.push_back("aux_a");
            return l->aux_a_ok;
        };
        hooks.create_aux_target_b_hook = [](GraphicsDeviceRestoreState&, void* ud) -> bool {
            auto* l = static_cast<RestoreLog*>(ud);
            l->events.push_back("aux_b");
            return l->aux_b_ok;
        };
        hooks.allocate_scratch = [](ScratchBuffer&, GraphicsDevice*, std::uint8_t dyn,
                                    std::uint32_t vb, std::uint32_t ib, void* ud) -> std::int32_t {
            assert(dyn == 1u && vb == kDeviceRestoreScratchVertexBytes &&
                   ib == kDeviceRestoreScratchIndexCount);
            auto* l = static_cast<RestoreLog*>(ud);
            l->events.push_back("scratch");
            return l->scratch_hr;
        };
        hooks.apply_defaults = [](GraphicsDeviceRestoreState& s, void* ud) {
            assert(s.device_lost_a74 == 0u);
            static_cast<RestoreLog*>(ud)->events.push_back("defaults");
        };

        // Early return true when device_flag_7c != 0 (no lock taken).
        assert(restore_graphics_device(st, hooks));
        assert(rlog.events.empty() && st.device_lost_a74 == 1u);

        // Full success sequence.
        st.device_flag_7c = 0u;
        assert(restore_graphics_device(st, hooks));
        assert(st.device_lost_a74 == 0u);
        assert((rlog.events == std::vector<std::string>{
                    "lock", "mgr", "l0", "l1", "queries", "colour",
                    "effect", "aux_a", "aux_b", "scratch", "defaults", "unlock"}));

        // Failure at listener 0 short-circuits and still unlocks.
        rlog.events.clear();
        st.device_lost_a74 = 1u;
        rlog.l0_ok = false;
        assert(!restore_graphics_device(st, hooks));
        assert(st.device_lost_a74 == 1u);
        assert((rlog.events == std::vector<std::string>{"lock", "mgr", "l0", "unlock"}));

        // Failure at scratch buffer short-circuits before clearing device_lost_a74.
        rlog.events.clear();
        rlog.l0_ok = true;
        rlog.scratch_hr = -1;
        assert(!restore_graphics_device(st, hooks));
        assert(st.device_lost_a74 == 1u);
        assert((rlog.events == std::vector<std::string>{
                    "lock", "mgr", "l0", "l1", "queries", "colour",
                    "effect", "aux_a", "aux_b", "scratch", "unlock"}));
    }

    // 81. update_device_sampler_bias (Decomp/native/device_sampler_bias_update.S, VA 0x4adb10).
    {
        struct SamplerLog {
            int calls = 0;
            std::uint32_t last_sampler = 0;
            std::uint32_t last_type = 0;
            std::uint32_t last_value = 0;
        } slog;
        DeviceSamplerBiasHooks shooks{};
        shooks.user_data = &slog;
        shooks.set_sampler_state = [](GraphicsDevice*, std::uint32_t sampler,
                                      std::uint32_t stype, std::uint32_t val, void* ud) -> std::int32_t {
            auto* l = static_cast<SamplerLog*>(ud);
            ++l->calls;
            l->last_sampler = sampler;
            l->last_type = stype;
            l->last_value = val;
            return 0;
        };

        DeviceSamplerBiasState sb{};
        // Disabled => no-op.
        update_device_sampler_bias(sb, 2u, 0u, 5u, shooks);
        assert(slog.calls == 0 && sb.sampler_bias_bits_9ac[2] == 0u);

        sb.enabled_9a8 = 1u;
        // Cached 0.0f == (float)0u => skips SetSamplerState.
        update_device_sampler_bias(sb, 2u, 0u, 0u, shooks);
        assert(slog.calls == 0);

        // Cached 0.0f != (float)5u => stores raw bits 5u and calls SetSamplerState(2, 8, 5).
        update_device_sampler_bias(sb, 2u, 99u, 5u, shooks);
        assert(slog.calls == 1 && sb.sampler_bias_bits_9ac[2] == 5u);
        assert(slog.last_sampler == 2u && slog.last_type == kSamplerStateMipMapLodBias && slog.last_value == 5u);

        // High-bit unsigned value (0x80000000u -> +2147483648.0f) updates and stores raw 0x80000000u (-0.0f).
        update_device_sampler_bias(sb, 3u, 0u, 0x80000000u, shooks);
        assert(slog.calls == 2 && sb.sampler_bias_bits_9ac[3] == 0x80000000u);

        // Now slot 3 holds -0.0f (0x80000000u), which is ordered-equal to (float)0u => skips!
        update_device_sampler_bias(sb, 3u, 0u, 0u, shooks);
        assert(slog.calls == 2 && sb.sampler_bias_bits_9ac[3] == 0x80000000u);

        // NaN in cache triggers update even for value_bits == 0u (unordered ucomiss).
        sb.sampler_bias_bits_9ac[4] = 0x7fc00000u;
        update_device_sampler_bias(sb, 4u, 0u, 0u, shooks);
        assert(slog.calls == 3 && sb.sampler_bias_bits_9ac[4] == 0u);
    }

    // 82. floor_float (source-1887, Decomp/native/floor_float.S, VA 0x426d20).
    {
        auto bits_of = [](float f) -> std::uint32_t {
            std::uint32_t b = 0;
            std::memcpy(&b, &f, sizeof(b));
            return b;
        };
        assert(floor_float(0.0f) == 0.0f && bits_of(floor_float(0.0f)) == 0x00000000u);
        assert(bits_of(floor_float(-0.0f)) == 0x80000000u);
        assert(floor_float(3.75f) == 3.0f);
        assert(floor_float(-3.25f) == -4.0f);
        assert(floor_float(-4.0f) == -4.0f);
        assert(floor_float(1080.5f) == 1080.0f);
        assert(std::isinf(floor_float(std::numeric_limits<float>::infinity())) &&
               floor_float(std::numeric_limits<float>::infinity()) > 0.0f);
        assert(std::isinf(floor_float(-std::numeric_limits<float>::infinity())) &&
               floor_float(-std::numeric_limits<float>::infinity()) < 0.0f);
        assert(std::isnan(floor_float(std::numeric_limits<float>::quiet_NaN())));
    }

    // 83. fit_dimensions (Decomp/native/fit_dimensions.S, VA 0x4a1c30).
    {
        // Exact 16:9 stays unchanged.
        std::uint32_t w = 1920u, h = 1080u;
        fit_dimensions(w, h);
        assert(w == 1920u && h == 1080u);

        // 16:10 (taller than 16:9) shrinks height to 1080.
        w = 1920u;
        h = 1200u;
        fit_dimensions(w, h);
        assert(w == 1920u && h == 1080u);

        // 4:3 shrinks height to 576.
        w = 1024u;
        h = 768u;
        fit_dimensions(w, h);
        assert(w == 1024u && h == 576u);

        // Ultrawide (wider than 16:9) shrinks width to 1920.
        w = 2560u;
        h = 1080u;
        fit_dimensions(w, h);
        assert(w == 1920u && h == 1080u);

        // Zero dimensions stay zero.
        w = 0u;
        h = 0u;
        fit_dimensions(w, h);
        assert(w == 0u && h == 0u);
    }

    // 84. set_viewport_size (Decomp/native/viewport_size.S, VA 0x4a22e0).
    {
        ViewportSizeState vp{};
        WindowState win{};
        win.unknown_0c[2] = 777u;
        win.unknown_0c[3] = 888u;

        // fit_aspect_4b8 == 0: pass-through, offsets zeroed, WindowState untouched.
        vp.fit_aspect_4b8 = 0u;
        set_viewport_size(vp, 1920u, 1200u, &win);
        assert(vp.requested_width_48c == 1920u && vp.requested_height_490 == 1200u);
        assert(vp.viewport_width_494 == 1920u && vp.viewport_height_498 == 1200u);
        assert(vp.viewport_x_49c == 0u && vp.viewport_y_4a0 == 0u);
        assert(vp.scaled_height_294 == 118); // 1200 / 10 - 2
        assert(win.unknown_0c[2] == 777u && win.unknown_0c[3] == 888u);

        // fit_aspect_4b8 == 1: letterbox 1920x1200 -> 1920x1080, offset (0, 60).
        vp.fit_aspect_4b8 = 1u;
        set_viewport_size(vp, 1920u, 1200u, &win);
        assert(vp.requested_width_48c == 1920u && vp.requested_height_490 == 1200u);
        assert(vp.viewport_width_494 == 1920u && vp.viewport_height_498 == 1080u);
        assert(vp.viewport_x_49c == 0u && vp.viewport_y_4a0 == 60u);
        assert(vp.scaled_height_294 == 106); // 1080 / 10 - 2
        assert(win.unknown_0c[2] == 0u && win.unknown_0c[3] == 60u);

        // fit_aspect_4b8 == 1: pillarbox 2560x1080 -> 1920x1080, offset (320, 0).
        set_viewport_size(vp, 2560u, 1080u, &win);
        assert(vp.viewport_width_494 == 1920u && vp.viewport_height_498 == 1080u);
        assert(vp.viewport_x_49c == 320u && vp.viewport_y_4a0 == 0u);
        assert(win.unknown_0c[2] == 320u && win.unknown_0c[3] == 0u);

        // Custom fit_dimensions_hook override.
        int hook_calls = 0;
        ViewportSizeHooks vhooks{};
        vhooks.user_data = &hook_calls;
        vhooks.fit_dimensions_hook = [](std::uint32_t& w, std::uint32_t& h, void* ud) {
            ++(*static_cast<int*>(ud));
            w = 800u;
            h = 450u;
        };
        set_viewport_size(vp, 1000u, 650u, &win, vhooks);
        assert(hook_calls == 1);
        assert(vp.viewport_width_494 == 800u && vp.viewport_height_498 == 450u);
        assert(vp.viewport_x_49c == 100u && vp.viewport_y_4a0 == 100u);
        assert(vp.scaled_height_294 == 43);
        assert(win.unknown_0c[2] == 100u && win.unknown_0c[3] == 100u);
    }

    // 85. enumerate_display_modes (Decomp/native/display_modes.S, VA 0x4a29d0).
    {
        struct MockD3d9State {
            std::uint32_t mode_count = 3u;
            std::vector<std::pair<std::int32_t, D3dDisplayMode>> modes;
            int msaa_calls = 0;
            // Allow 2x and 4x completely; fail 3x on step 2 (depth windowed), 8x on step 3 (fs bb), 16x on step 4 (fs depth).
        } d3d_ctx;
        d3d_ctx.modes = {
            {0, D3dDisplayMode{1280u, 720u, 60u, kFormatX8R8G8B8}},
            {-1, D3dDisplayMode{640u, 480u, 60u, kFormatX8R8G8B8}},
            {0, D3dDisplayMode{1920u, 1080u, 144u, kFormatX8R8G8B8}},
        };

        Direct3D9Vtable d3d_vt{};
        d3d_vt.check_device_multisample_type = [](Direct3D9* self,
                                                  std::uint32_t adapter,
                                                  std::uint32_t dev_type,
                                                  std::uint32_t fmt,
                                                  std::int32_t windowed,
                                                  std::uint32_t msaa,
                                                  std::uint32_t* quality) -> std::int32_t {
            assert(adapter == 0u && dev_type == 1u && quality == nullptr);
            auto* ctx = static_cast<MockD3d9State*>(self->user_data);
            ++ctx->msaa_calls;
            if (msaa == 2u || msaa == 4u) {
                return 0;
            }
            if (msaa == 3u) {
                return (windowed == 1 && fmt == 75u) ? -1 : 0; // fail step 2
            }
            if (msaa == 8u) {
                return (windowed == 0 && fmt == 22u) ? -1 : 0; // fail step 3
            }
            if (msaa == 16u) {
                return (windowed == 0 && fmt == 75u) ? -1 : 0; // fail step 4
            }
            return -1;
        };
        d3d_vt.get_adapter_mode_count = [](Direct3D9* self, std::uint32_t adapter,
                                           std::uint32_t fmt) -> std::uint32_t {
            assert(adapter == 0u && fmt == kFormatX8R8G8B8);
            return static_cast<MockD3d9State*>(self->user_data)->mode_count;
        };
        d3d_vt.enum_adapter_modes = [](Direct3D9* self, std::uint32_t adapter,
                                       std::uint32_t fmt, std::uint32_t idx,
                                       D3dDisplayMode* out) -> std::int32_t {
            assert(adapter == 0u && fmt == kFormatX8R8G8B8);
            const auto& entry = static_cast<MockD3d9State*>(self->user_data)->modes[idx];
            *out = entry.second;
            return entry.first;
        };

        Direct3D9 d3d9{&d3d_vt, &d3d_ctx};
        DisplayModesState dms{};
        dms.d3d9_70 = &d3d9;
        dms.multisample_mask_288 = 0xffffffffu; // must be cleared before probing

        assert(enumerate_display_modes(dms, 0u, 1u, 21u, 22u, 75u));
        assert(dms.multisample_mask_288 == ((1u << 2u) | (1u << 4u)));
        // Verify short-circuiting: 2x(4) + 3x(2) + 4x(4) + 8x(3) + 16x(4) + 10 others(1 each) = 27 calls.
        assert(d3d_ctx.msaa_calls == 27);
        assert(dms.modes_27c.size() == 2u);
        assert(dms.modes_27c[0].width == 1280u && dms.modes_27c[0].height == 720u &&
               dms.modes_27c[0].other[0] == 0u && dms.modes_27c[0].other[1] == 0u &&
               dms.modes_27c[0].other[2] == 60u && dms.modes_27c[0].other[3] == 0u);
        assert(dms.modes_27c[1].width == 1920u && dms.modes_27c[1].height == 1080u &&
               dms.modes_27c[1].other[2] == 144u);

        // Empty modes sets error_54 and returns false.
        DisplayModesState empty_dms{};
        empty_dms.d3d9_70 = &d3d9;
        d3d_ctx.mode_count = 0u;
        assert(!enumerate_display_modes(empty_dms, 0u, 1u, 21u, 22u, 75u));
        assert(empty_dms.error_54 == "Failed to find any suitable display modes!");

        // Overflow mode_count triggers length_error hook.
        d3d_ctx.mode_count = kDisplayModeMaxCount + 1u;
        std::string len_err;
        DisplayModesHooks dm_hooks{};
        dm_hooks.user_data = &len_err;
        dm_hooks.length_error = [](const char* msg, void* ud) {
            *static_cast<std::string*>(ud) = msg;
        };
        assert(!enumerate_display_modes(empty_dms, 0u, 1u, 21u, 22u, 75u, dm_hooks));
        assert(len_err == "vector<T> too long");
    }

    // 86 & 87. create_effect_target (0x4a5530) & create_aux_target_a (0x4a56c0),
    // plus restore_graphics_device fallback integration.
    {
        struct TargetMock {
            std::int32_t tex_hr = 0;
            std::int32_t surf_hr = 0;
            std::uint32_t last_fmt = 0;
            int tex_calls = 0;
            int surf_calls = 0;
            ComResource dummy_tex{};
            ComResource dummy_surf{};
        } tm;

        ComResourceVtable tex_vt{};
        tex_vt.get_surface_level = [](ComResource* self, std::uint32_t level,
                                      ComResource** out) -> std::int32_t {
            assert(level == 0u);
            auto* m = static_cast<TargetMock*>(self->user_data);
            ++m->surf_calls;
            if (m->surf_hr >= 0) {
                *out = &m->dummy_surf;
            }
            return m->surf_hr;
        };
        tm.dummy_tex.vtable = &tex_vt;
        tm.dummy_tex.user_data = &tm;

        GraphicsDeviceVtable dev_vt{};
        dev_vt.create_texture = [](GraphicsDevice* self, std::uint32_t w, std::uint32_t h,
                                   std::uint32_t levels, std::uint32_t usage, std::uint32_t fmt,
                                   std::uint32_t pool, ComResource** out, void* shared) -> std::int32_t {
            assert(w == 1280u && h == 720u && levels == 1u && usage == 1u &&
                   pool == 0u && shared == nullptr);
            auto* m = static_cast<TargetMock*>(self->user_data);
            ++m->tex_calls;
            m->last_fmt = fmt;
            if (m->tex_hr >= 0) {
                *out = &m->dummy_tex;
            }
            return m->tex_hr;
        };
        GraphicsDevice dev{&dev_vt, &tm};

        GraphicsErrorFormatHooks err_hooks{};
        err_hooks.lookup_error_text = [](std::int32_t code, void*) -> const char* {
            return (code == -7) ? "E_TEX" : "E_SURF";
        };

        GraphicsRenderTargetsState rt{};
        rt.device_78 = &dev;
        rt.target_width_23c = 1280u;
        rt.target_height_240 = 720u;
        rt.effect_format_1fc = 113u; // D3DFMT_A16B16G16R16F

        // Disabled flags return true without device calls.
        assert(create_effect_target(rt, err_hooks));
        assert(create_aux_target_a(rt, err_hooks));
        assert(tm.tex_calls == 0 && tm.surf_calls == 0);

        // Effect target success.
        rt.effect_enabled_4bc = 1u;
        assert(create_effect_target(rt, err_hooks));
        assert(tm.tex_calls == 1 && tm.surf_calls == 1 && tm.last_fmt == 113u);
        assert(rt.effect_texture_434 == &tm.dummy_tex && rt.effect_surface_438 == &tm.dummy_surf);

        // Effect target CreateTexture failure.
        tm.tex_hr = -7;
        assert(!create_effect_target(rt, err_hooks));
        assert(rt.error_54 == "Failed to create effect target texture. Error: E_TEX");

        // Effect target GetSurfaceLevel failure.
        tm.tex_hr = 0;
        tm.surf_hr = -8;
        assert(!create_effect_target(rt, err_hooks));
        assert(rt.error_54 == "Failed to get effect target surface from texture. Error: E_SURF");

        // Aux target A success (always A8R8G8B8 = 0x15).
        tm.surf_hr = 0;
        rt.aux_a_enabled_a5e = 1u;
        assert(create_aux_target_a(rt, err_hooks));
        assert(tm.last_fmt == kFormatA8R8G8B8);
        assert(rt.aux_a_texture_43c == &tm.dummy_tex && rt.aux_a_surface_440 == &tm.dummy_surf);

        // Aux target A failure paths.
        tm.tex_hr = -7;
        assert(!create_aux_target_a(rt, err_hooks));
        assert(rt.error_54 == "Failed to create effect target texture. Error: E_TEX");
        tm.tex_hr = 0;
        tm.surf_hr = -8;
        assert(!create_aux_target_a(rt, err_hooks));
        assert(rt.error_54 == "Failed to get effect target surface from texture. Error: E_SURF");

        // restore_graphics_device invokes create_effect_target and create_aux_target_a fallbacks.
        tm.tex_hr = 0;
        tm.surf_hr = 0;
        tm.tex_calls = 0;
        rt.effect_texture_434 = nullptr;
        rt.aux_a_texture_43c = nullptr;
        GraphicsDeviceRestoreState rst{};
        rst.device_78 = &dev;
        rst.render_targets = &rt;
        GraphicsDeviceRestoreHooks rhooks{};
        rhooks.create_colour_targets_hook = [](GraphicsDeviceRestoreState&, void*) -> bool { return true; };
        rhooks.create_aux_target_b_hook = [](GraphicsDeviceRestoreState&, void*) -> bool { return true; };
        rhooks.allocate_scratch = [](ScratchBuffer&, GraphicsDevice*, std::uint8_t,
                                     std::uint32_t, std::uint32_t, void*) -> std::int32_t { return 0; };
        assert(restore_graphics_device(rst, rhooks));
        assert(tm.tex_calls == 2);
        assert(rt.effect_texture_434 == &tm.dummy_tex && rt.aux_a_texture_43c == &tm.dummy_tex);
    }

    // 88. measure_graphics_frame_interval (Decomp/native/graphics_frame_interval.S, VA 0x4a5b00).
    {
        struct FrameIntervalMock {
            std::int32_t mode_hr = 0;
            std::uint32_t refresh_rate = 60u;
            int present_calls = 0;
            std::vector<int> qpc_at_presents;
            std::int64_t qpc_values[2]{0, 0};
            int qpc_idx = 0;
        } fm;

        Direct3D9Vtable d3d_vt{};
        d3d_vt.get_adapter_display_mode = [](Direct3D9* self, std::uint32_t adapter,
                                             D3dDisplayMode* out) -> std::int32_t {
            assert(adapter == 1u);
            auto* m = static_cast<FrameIntervalMock*>(self->user_data);
            out->refresh_rate = m->refresh_rate;
            return m->mode_hr;
        };
        GraphicsDeviceVtable dev_vt{};
        dev_vt.present = [](GraphicsDevice* self, const void* a, const void* b,
                            void* c, const void* d) -> std::int32_t {
            assert(a == nullptr && b == nullptr && c == nullptr && d == nullptr);
            ++static_cast<FrameIntervalMock*>(self->user_data)->present_calls;
            return 0;
        };

        Direct3D9 d3d9{&d3d_vt, &fm};
        GraphicsDevice dev{&dev_vt, &fm};
        GraphicsFrameIntervalState fis{};
        fis.adapter_6c = 1u;
        fis.d3d9_70 = &d3d9;
        fis.device_78 = &dev;
        fis.qpc_ticks_per_unit_c00b50 = 10.0; // 10 ticks per microsecond

        GraphicsFrameIntervalHooks fhooks{};
        fhooks.user_data = &fm;
        fhooks.query_performance_counter = [](std::int64_t* out, void* ud) -> std::int32_t {
            auto* m = static_cast<FrameIntervalMock*>(ud);
            m->qpc_at_presents.push_back(m->present_calls);
            *out = m->qpc_values[m->qpc_idx++];
            return 1;
        };

        // Fast path: 60 Hz => 1000.0f / 60.0f ms, no Present calls.
        measure_graphics_frame_interval(fis, fhooks);
        assert(fm.present_calls == 0);
        assert(std::fabs(fis.frame_interval_4b4 - (1000.0f / 60.0f)) < 1e-5f);

        // Fallback path when refresh_rate == 0: 3 warmup Presents, QPC start, 10 Presents, QPC end.
        // Test 32-bit low-word wraparound: start_lo = 0xfffffff0, end_lo = 0x001869f0 => delta = 1600000 ticks
        // / 10.0 = 160000 us / 1000.0f / 10.0f = 16.0f ms per frame.
        fm.refresh_rate = 0u;
        fm.qpc_values[0] = static_cast<std::int64_t>(0x00000001fffffff0ULL);
        fm.qpc_values[1] = static_cast<std::int64_t>(0x00000002001869f0ULL);
        measure_graphics_frame_interval(fis, fhooks);
        assert(fm.present_calls == 13);
        assert((fm.qpc_at_presents == std::vector<int>{3, 13}));
        assert(std::fabs(fis.frame_interval_4b4 - 16.0f) < 1e-6f);
    }

    // 89. write_screenshot_capture (Decomp/native/screenshot_capture_write.S, VA 0x4a4fb0).
    {
        struct CaptureLog {
            std::vector<std::string> events;
            std::int32_t get_rt_hr = 0;
            std::int32_t lock_hr = 0;
            std::int32_t open_err = 0;
            ComResource* last_src = nullptr;
            ComResource* last_dst = nullptr;
            std::string opened_name;
            std::string opened_mode;
            std::vector<std::uint8_t> written;
            std::uint8_t pixels[2 * 16]{}; // 2 rows, pitch 16, width 2 (8 bytes/row + 8 padding)
        } clog;

        ComResource color0{};
        ComResource color1{};
        ComResource readback{};
        ComResourceVtable rb_vt{};
        rb_vt.lock_rect = [](ComResource* self, SurfaceLockedRect* out,
                             const void* rect, std::uint32_t flags) -> std::int32_t {
            assert(rect == nullptr && flags == kLockFlagReadOnly);
            auto* l = static_cast<CaptureLog*>(self->user_data);
            l->events.push_back("lock");
            out->pitch = 16;
            out->bits = l->pixels;
            return l->lock_hr;
        };
        rb_vt.unlock_rect = [](ComResource* self) -> std::int32_t {
            static_cast<CaptureLog*>(self->user_data)->events.push_back("unlock");
            return 0;
        };
        readback.vtable = &rb_vt;
        readback.user_data = &clog;

        GraphicsDeviceVtable dev_vt{};
        dev_vt.get_render_target_data = [](GraphicsDevice* self, ComResource* src,
                                           ComResource* dst) -> std::int32_t {
            auto* l = static_cast<CaptureLog*>(self->user_data);
            l->events.push_back("get_rt_data");
            l->last_src = src;
            l->last_dst = dst;
            return l->get_rt_hr;
        };
        GraphicsDevice dev{&dev_vt, &clog};

        ScreenshotCaptureHooks chooks{};
        chooks.user_data = &clog;
        chooks.fopen_s = [](void** out_file, const char* name, const char* mode,
                            void* ud) -> std::int32_t {
            auto* l = static_cast<CaptureLog*>(ud);
            l->events.push_back("fopen_s");
            l->opened_name = name;
            l->opened_mode = mode;
            if (l->open_err == 0) {
                *out_file = ud;
            }
            return l->open_err;
        };
        chooks.fwrite = [](const void* ptr, std::size_t sz, std::size_t cnt,
                           void*, void* ud) -> std::size_t {
            auto* l = static_cast<CaptureLog*>(ud);
            const auto* bytes = static_cast<const std::uint8_t*>(ptr);
            l->written.insert(l->written.end(), bytes, bytes + sz * cnt);
            return cnt;
        };
        chooks.fflush = [](void*, void* ud) -> std::int32_t {
            static_cast<CaptureLog*>(ud)->events.push_back("fflush");
            return 0;
        };
        chooks.fclose = [](void*, void* ud) -> std::int32_t {
            static_cast<CaptureLog*>(ud)->events.push_back("fclose");
            return 0;
        };
        chooks.cleanup_pending = [](DevicePendingTargets&, void* ud) {
            static_cast<CaptureLog*>(ud)->events.push_back("cleanup");
        };

        DevicePendingTargets pt{};
        pt.graphics = &dev;
        pt.resources[2] = &color0;
        pt.resources[3] = &color1;
        pt.resources[5] = &readback;
        pt.viewport.width = 2u;
        pt.viewport.height = 2u;

        // Unbound => immediate no-op without cleanup.
        std::uint32_t cap_idx = 7u;
        pt.bound = 0u;
        write_screenshot_capture(pt, cap_idx, chooks);
        assert(clog.events.empty() && cap_idx == 7u);

        // Full success with mode == 1 and color_index == 1 (selects color1).
        // Row 0 (top):    pixel0 = 0x11223344, pixel1 = 0x00556677
        // Row 1 (bottom): pixel0 = 0x228899aa, pixel1 = 0x00bbccdd
        auto put_px = [&](std::size_t off, std::uint32_t v) {
            clog.pixels[off + 0] = static_cast<std::uint8_t>(v & 0xffu);
            clog.pixels[off + 1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
            clog.pixels[off + 2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
            clog.pixels[off + 3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
        };
        put_px(0, 0x11223344u);
        put_px(4, 0x00556677u);
        put_px(16, 0x228899aau);
        put_px(20, 0x00bbccddu);

        pt.bound = 1u;
        pt.mode = 1u;
        pt.bound_mode = 1u;
        pt.color_index = 1u;
        write_screenshot_capture(pt, cap_idx, chooks);
        assert(pt.bound == 0u && pt.bound_mode == 0u);
        assert(clog.last_src == &color1 && clog.last_dst == &readback);
        assert(clog.opened_name == "capture_7.bmp" && clog.opened_mode == "wb");
        assert(cap_idx == 8u);
        assert((clog.events == std::vector<std::string>{
                    "get_rt_data", "lock", "fopen_s", "fflush", "fclose", "unlock", "cleanup"}));
        // 14 + 40 + 2 rows * 8 bytes = 70 bytes total.
        assert(clog.written.size() == 70u);
        // Check BMP signature "BM" and file size 70 (0x46) and offset 54 (0x36).
        assert(clog.written[0] == 'B' && clog.written[1] == 'M');
        assert(clog.written[2] == 70u && clog.written[10] == 0x36u);
        // Check BITMAPINFOHEADER size=40, w=2, h=2, planes=1, bpp=32, 96 DPI (0x0ec4).
        assert(clog.written[14] == 40u && clog.written[18] == 2u && clog.written[22] == 2u);
        assert(clog.written[26] == 1u && clog.written[28] == 32u);
        assert(clog.written[38] == 0xc4u && clog.written[39] == 0x0eu);
        // Bottom row written first with alpha forced to 0xff: 0xff8899aa, 0xffbbccdd.
        assert(clog.written[54] == 0xaau && clog.written[57] == 0xffu);
        assert(clog.written[58] == 0xddu && clog.written[61] == 0xffu);
        // Top row written second with alpha forced to 0xff: 0xff223344, 0xff556677.
        assert(clog.written[62] == 0x44u && clog.written[65] == 0xffu);
        assert(clog.written[66] == 0x77u && clog.written[69] == 0xffu);

        // fopen_s failure: unlocks and cleans up without incrementing capture index.
        clog.events.clear();
        clog.open_err = 13;
        pt.bound = 1u;
        pt.mode = 0u; // selects color0 even though color_index == 1
        write_screenshot_capture(pt, cap_idx, chooks);
        assert(clog.last_src == &color0 && cap_idx == 8u);
        assert((clog.events == std::vector<std::string>{
                    "get_rt_data", "lock", "fopen_s", "unlock", "cleanup"}));

        // GetRenderTargetData failure: skips lock/fopen/unlock, still cleans up.
        clog.events.clear();
        clog.get_rt_hr = -1;
        pt.bound = 1u;
        write_screenshot_capture(pt, cap_idx, chooks);
        assert((clog.events == std::vector<std::string>{"get_rt_data", "cleanup"}));
    }

    // 90. initialize_render_target_dimensions (Decomp/native/render_target_dimensions_initialize.S, VA 0x53d2d0).
    {
        RenderTargetDimensions dims{};
        initialize_render_target_dimensions(dims, 1920, 1080);
        assert(dims.base_width == 1920 && dims.base_height == 1080);

        const std::int32_t expected_w[23] = {
            1920, 1920, 960, 1920, 1920, 1920, 1920, 1920, 1920,
            480, 960, 960, 1920, 960, 480, 240, 1920, 960, 480,
            320, 320, 960, 960,
        };
        const std::int32_t expected_h[23] = {
            1080, 1080, 540, 1080, 1080, 1080, 1080, 1080, 1080,
            270, 540, 540, 1080, 540, 270, 135, 1080, 540, 270,
            180, 180, 540, 540,
        };
        for (std::size_t i = 0; i < RenderTargetDimensions::kSlotCount; ++i) {
            assert(dims.widths[i] == expected_w[i]);
            assert(dims.heights[i] == expected_h[i]);
        }

        // Negative odd inputs distinguish arithmetic shift (sar -> -4) from signed division (/ 2 -> -3).
        initialize_render_target_dimensions(dims, -7, -9);
        assert(dims.widths[2] == -4 && dims.heights[2] == -5);   // sar 1
        assert(dims.widths[9] == -2 && dims.heights[9] == -3);   // sar 2
        assert(dims.widths[15] == -1 && dims.heights[15] == -2); // sar 3
        assert(dims.widths[19] == 320 && dims.heights[19] == 180);
        assert(dims.widths[21] == -3 && dims.heights[21] == -4); // signed / 2 toward zero
        assert(dims.widths[22] == -3 && dims.heights[22] == -4);
    }

    // 91. format_graphics_error_message (Decomp/native/graphics_error_message.S, VA 0x44f160).
    {
        struct FmtLog {
            char msg[32] = "Device lost";
            char* freed = nullptr;
            std::uint32_t last_flags = 0;
            std::uint32_t last_id = 0;
            bool provide_buf = true;
        } flog;

        GraphicsErrorMessageHooks fhooks{};
        fhooks.user_data = &flog;
        fhooks.format_message = [](std::uint32_t flags, const void* src, std::uint32_t id,
                                   std::uint32_t lang, char** out_buf, std::uint32_t min_sz,
                                   void* args, void* ud) -> std::uint32_t {
            assert(src == nullptr && lang == 0u && min_sz == 0u && args == nullptr);
            auto* l = static_cast<FmtLog*>(ud);
            l->last_flags = flags;
            l->last_id = id;
            *out_buf = l->provide_buf ? l->msg : nullptr;
            return l->provide_buf ? 11u : 0u;
        };
        fhooks.local_free = [](char* buf, void* ud) {
            static_cast<FmtLog*>(ud)->freed = buf;
        };

        // System FormatMessageA hit copies text and frees buffer with LocalFree.
        const std::string hit = format_graphics_error_message(0x8876086cu, fhooks);
        assert(hit == "Device lost");
        assert(flog.last_flags == kFormatMessageSystemFlags && flog.last_id == 0x8876086cu);
        assert(flog.freed == flog.msg);

        // Fallback format when FormatMessageA yields null buffer.
        flog.provide_buf = false;
        flog.freed = nullptr;
        const std::string miss = format_graphics_error_message(0x8876086cu, fhooks);
        assert(miss == "Unknown error 0x8876086c (-2005530516)");
        assert(flog.freed == nullptr);
    }

    // 92. construct_cp1252_wide_string (Decomp/native/cp1252_wide_construct.S, VA 0x44f3e0).
    {
        // Default Windows-1252 conversion: ASCII + 0x80 (€) + 0x99 (™) + 0xe9 (é).
        const char sample[] = {'A', '\x80', '\x99', '\xe9', '\0'};
        const std::u16string wide = construct_cp1252_wide_string(sample);
        assert(wide.size() == 4u);
        assert(wide[0] == u'A' && wide[1] == 0x20acu && wide[2] == 0x2122u && wide[3] == 0x00e9u);

        // Two-pass hook sequence and custom allocator/deleter verification.
        struct CpLog {
            int calls = 0;
            std::uint32_t alloc_bytes = 0;
            bool deleted = false;
            char16_t storage[8]{};
        } cplog;

        Cp1252WideHooks chooks{};
        chooks.user_data = &cplog;
        chooks.multi_byte_to_wide_char = [](std::uint32_t cp, std::uint32_t flags,
                                            const char* src, std::int32_t cb,
                                            char16_t* dst, std::int32_t cch,
                                            void* ud) -> std::int32_t {
            assert(cp == kCodePageWindows1252 && flags == 0u && cb == -1);
            auto* l = static_cast<CpLog*>(ud);
            ++l->calls;
            if (dst == nullptr && cch == 0) {
                return static_cast<std::int32_t>(std::strlen(src) + 1u);
            }
            assert(cch == 4);
            dst[0] = u'O';
            dst[1] = u'K';
            dst[2] = u'\0'; // early NUL stops scan before trailing code unit
            dst[3] = u'X';
            return 4;
        };
        chooks.allocate_array = [](std::uint32_t bytes, void* ud) -> char16_t* {
            auto* l = static_cast<CpLog*>(ud);
            l->alloc_bytes = bytes;
            return l->storage;
        };
        chooks.delete_array = [](char16_t* ptr, void* ud) {
            auto* l = static_cast<CpLog*>(ud);
            assert(ptr == l->storage);
            l->deleted = true;
        };

        const std::u16string hooked = construct_cp1252_wide_string("abc", chooks);
        assert(cplog.calls == 2 && cplog.alloc_bytes == 8u && cplog.deleted);
        assert(hooked == u"OK");
    }

    // 93. show_graphics_startup_wide_message (Decomp/native/graphics_startup_wide_message.S, VA 0x44f4f0).
    {
        struct MsgBoxLog {
            std::uint32_t hwnd = 99u;
            std::uint32_t type = 0u;
            std::uint32_t title_id = 0u;
            std::u16string text;
            std::u16string caption;
            int calls = 0;
            StartupMessageService svc{};
        } mblog;

        StartupMessageServiceVtable svc_vt{};
        svc_vt.get_wide_string = [](StartupMessageService* self, std::uint32_t id) -> const char16_t* {
            static_cast<MsgBoxLog*>(self->user_data)->title_id = id;
            return u"Riff Racer";
        };
        mblog.svc.vtable = &svc_vt;
        mblog.svc.user_data = &mblog;

        GraphicsStartupMessageHooks mhooks{};
        mhooks.user_data = &mblog;
        mhooks.get_service = [](void* ud) -> StartupMessageService* {
            return &static_cast<MsgBoxLog*>(ud)->svc;
        };
        mhooks.message_box_w = [](std::uint32_t hwnd, const char16_t* text,
                                  const char16_t* caption, std::uint32_t type,
                                  void* ud) -> std::int32_t {
            auto* l = static_cast<MsgBoxLog*>(ud);
            ++l->calls;
            l->hwnd = hwnd;
            l->type = type;
            l->text = text;
            l->caption = caption;
            return 1;
        };

        show_graphics_startup_wide_message("Direct3D init failed \x80", mhooks);
        assert(mblog.calls == 1);
        assert(mblog.hwnd == 0u && mblog.type == kMessageBoxIconError);
        assert(mblog.title_id == kStartupMessageTitleId);
        assert(mblog.caption == u"Riff Racer");
        assert(mblog.text == std::u16string(u"Direct3D init failed ") + char16_t(0x20acu));

        // Null service still invokes MessageBoxW with empty caption.
        mhooks.get_service = nullptr;
        show_graphics_startup_wide_message("Fatal", mhooks);
        assert(mblog.calls == 2 && mblog.text == u"Fatal" && mblog.caption.empty());
    }

    // 94. initialize_graphics_manager_lock (Decomp/native/graphics_lock_initialize.S, VA 0x536340).
    {
        struct LockInitLog {
            void* lock_arg = nullptr;
            std::uint32_t spin_count = 0;
            int cs_calls = 0;
            int u32_reserves = 0;
            int slot16_reserves = 0;
            std::uint32_t last_u32_cap = 0;
            std::uint32_t last_slot16_cap = 0;
            std::uint32_t buf_a[256]{};
            std::uint32_t buf_b[256]{};
            std::uint32_t buf_c[256]{};
            std::uint8_t slot16_buf[24 * 16]{};
        } llog;

        int lock_cookie = 42;
        GraphicsManagerState mgr{};
        mgr.flag_04 = 9u;
        mgr.lock_208 = &lock_cookie;
        mgr.dims.base_width = 777;
        mgr.dims.widths[5] = 999;
        mgr.slots_d4[11] = 123u;
        mgr.slots_130[22] = 456u;
        mgr.fields_18c[7] = 88u;
        mgr.flag_1bc = 1u;
        mgr.extra_238[4] = 55u;
        mgr.field_25c = 12u;
        mgr.field_260 = 0u;

        GraphicsManagerLockInitHooks lhooks{};
        lhooks.user_data = &llog;
        lhooks.initialize_critical_section_and_spin_count =
            [](void* lock, std::uint32_t spin, void* ud) {
                auto* l = static_cast<LockInitLog*>(ud);
                l->lock_arg = lock;
                l->spin_count = spin;
                ++l->cs_calls;
            };
        lhooks.reserve_u32_vector =
            [](GraphicsManagerPointerVector& vec, std::uint32_t cap, void* ud) {
                auto* l = static_cast<LockInitLog*>(ud);
                l->last_u32_cap = cap;
                std::uint32_t* storage =
                    (l->u32_reserves == 0) ? l->buf_a : (l->u32_reserves == 1 ? l->buf_b : l->buf_c);
                vec.begin = storage;
                vec.end = storage;
                vec.capacity_end = storage + cap;
                ++l->u32_reserves;
            };
        lhooks.reserve_slot16_vector =
            [](GraphicsSlot16Vector& vec, std::uint32_t cap, void* ud) {
                auto* l = static_cast<LockInitLog*>(ud);
                l->last_slot16_cap = cap;
                vec.begin = l->slot16_buf;
                vec.end = l->slot16_buf;
                vec.capacity_end = l->slot16_buf + cap * kGraphicsSlot16Stride;
                ++l->slot16_reserves;
            };

        GraphicsManagerState* ret = initialize_graphics_manager_lock(mgr, lhooks);
        assert(ret == &mgr);
        assert(mgr.vtable == kGraphicsManagerVtable && mgr.flag_04 == 0u);
        assert(mgr.dims.base_width == 0 && mgr.dims.base_height == 0);
        assert(mgr.word_10 == 0u && mgr.field_14 == 0u && mgr.field_18 == 0u);
        assert(llog.cs_calls == 1 && llog.lock_arg == &lock_cookie);
        assert(llog.spin_count == kGraphicsLockSpinCount);
        assert(llog.u32_reserves == 3 && llog.last_u32_cap == kGraphicsManagerPointerReserveCount);
        assert(llog.slot16_reserves == 1 &&
               llog.last_slot16_cap == kGraphicsManagerRecord16ReserveCount);
        assert(mgr.field_25c == 0u && mgr.field_260 == 0xffffffffu);
        assert(mgr.flag_1bc == 0u);
        for (std::uint32_t s : mgr.sentinel_1cc) assert(s == 0xffffffffu);
        for (std::uint32_t f : mgr.fields_18c) assert(f == 0u);
        for (std::uint32_t e : mgr.extra_238) assert(e == 0u);
        for (std::size_t i = 0; i < RenderTargetDimensions::kSlotCount; ++i) {
            assert(mgr.dims.widths[i] == 0 && mgr.dims.heights[i] == 0);
            assert(mgr.slots_d4[i] == 0u && mgr.slots_130[i] == 0u);
        }
    }

    // 95. create_shader_pair (Decomp/native/shader_pair_create.S, VA 0x52d840).
    {
        struct PairEnv {
            int fail_step = 0; // 1=VS, 2=VS CT, 3=PS, 4=PS CT, 0=none
            int ct_calls = 0;
            std::vector<int> release_order;
            ComResource vs{}, vct{}, ps{}, pct{};
            ComResourceVtable vt{};
        } penv;

        penv.vt.release = [](ComResource* self) -> std::uint32_t {
            auto* e = static_cast<PairEnv*>(self->user_data);
            if (self == &e->vs) e->release_order.push_back(1);
            else if (self == &e->vct) e->release_order.push_back(2);
            else if (self == &e->ps) e->release_order.push_back(3);
            else if (self == &e->pct) e->release_order.push_back(4);
            return 0u;
        };
        penv.vs.vtable = &penv.vt; penv.vs.user_data = &penv;
        penv.vct.vtable = &penv.vt; penv.vct.user_data = &penv;
        penv.ps.vtable = &penv.vt; penv.ps.user_data = &penv;
        penv.pct.vtable = &penv.vt; penv.pct.user_data = &penv;

        ShaderPairCreateHooks phooks{};
        phooks.user_data = &penv;
        phooks.create_vertex_shader = [](GraphicsDevice*, const void*, ComResource** out, void* ud) -> std::int32_t {
            auto* e = static_cast<PairEnv*>(ud);
            if (e->fail_step == 1) return -1;
            *out = &e->vs;
            return 0;
        };
        phooks.create_pixel_shader = [](GraphicsDevice*, const void*, ComResource** out, void* ud) -> std::int32_t {
            auto* e = static_cast<PairEnv*>(ud);
            if (e->fail_step == 3) return -1;
            *out = &e->ps;
            return 0;
        };
        phooks.get_shader_constant_table = [](const void*, ComResource** out, void* ud) -> std::int32_t {
            auto* e = static_cast<PairEnv*>(ud);
            ++e->ct_calls;
            if (e->ct_calls == 1) {
                if (e->fail_step == 2) return -1;
                *out = &e->vct;
                return 0;
            }
            if (e->fail_step == 4) return -1;
            *out = &e->pct;
            return 0;
        };

        GraphicsDevice dev{};
        const std::uint32_t vs_bc = 1u, ps_bc = 2u;

        // Full success.
        ShaderRecord rec{};
        assert(create_shader_pair(rec, &dev, &vs_bc, &ps_bc, phooks));
        assert(rec.vertex_shader == &penv.vs && rec.vertex_constants == &penv.vct);
        assert(rec.pixel_shader == &penv.ps && rec.pixel_constants == &penv.pct);
        assert(penv.release_order.empty());

        // Step 1 fail: nothing touched.
        rec = {};
        penv.fail_step = 1; penv.ct_calls = 0; penv.release_order.clear();
        assert(!create_shader_pair(rec, &dev, &vs_bc, &ps_bc, phooks));
        assert(penv.release_order.empty());

        // Step 2 fail: releases VS only.
        rec = {};
        penv.fail_step = 2; penv.ct_calls = 0; penv.release_order.clear();
        assert(!create_shader_pair(rec, &dev, &vs_bc, &ps_bc, phooks));
        assert(rec.vertex_shader == nullptr);
        assert(penv.release_order == std::vector<int>({1}));

        // Step 3 fail: releases VCT then VS.
        rec = {};
        penv.fail_step = 3; penv.ct_calls = 0; penv.release_order.clear();
        assert(!create_shader_pair(rec, &dev, &vs_bc, &ps_bc, phooks));
        assert(rec.vertex_shader == nullptr && rec.vertex_constants == nullptr);
        assert(penv.release_order == std::vector<int>({2, 1}));

        // Step 4 fail: releases PS -> VCT -> VS in exact reverse order.
        rec = {};
        penv.fail_step = 4; penv.ct_calls = 0; penv.release_order.clear();
        assert(!create_shader_pair(rec, &dev, &vs_bc, &ps_bc, phooks));
        assert(rec.pixel_shader == nullptr && rec.vertex_constants == nullptr &&
               rec.vertex_shader == nullptr);
        assert(penv.release_order == std::vector<int>({3, 2, 1}));
    }

    // 96. probe_graphics_capabilities (Decomp/native/graphics_capabilities.S, VA 0x4a2be0).
    {
        struct CapsEnv {
            Direct3D9 d3d{};
            Direct3D9Vtable vt{};
            bool fail_create = false;
            bool fail_adapter_mode = false;
            bool fail_display_fmt = false;
            bool fail_intensity_fmt = false;
            bool fail_ia_fmt = false;
            bool fail_argb_fmt = false;
            bool fail_caps = false;
            bool fail_depth_fmt = false;
            bool fail_msaa_windowed_depth = false;
            bool force_sw_vs = false;
            std::uint32_t dev_caps = kD3dDevCapsHwTransformAndLight | kD3dDevCapsPureDevice;
            std::uint32_t max_aniso = 8u;
            int d3d_releases = 0;
            int msaa_checks = 0;
            std::string module_checked;
        } cenv;

        cenv.vt.get_adapter_display_mode = [](Direct3D9* self, std::uint32_t, D3dDisplayMode* out) -> std::int32_t {
            auto* e = static_cast<CapsEnv*>(self->user_data);
            if (e->fail_adapter_mode) return -5;
            out->width = 1920u;
            out->height = 1080u;
            out->refresh_rate = 60u;
            out->format = kFormatX8R8G8B8;
            return 0;
        };
        cenv.vt.check_device_multisample_type = [](Direct3D9* self, std::uint32_t, std::uint32_t,
                                                   std::uint32_t fmt, std::int32_t windowed,
                                                   std::uint32_t msaa, std::uint32_t*) -> std::int32_t {
            auto* e = static_cast<CapsEnv*>(self->user_data);
            ++e->msaa_checks;
            if (e->fail_msaa_windowed_depth && windowed == 1 && fmt == kFormatD24S8 && msaa == 4u) {
                return -1;
            }
            return 0;
        };
        cenv.d3d.vtable = &cenv.vt;
        cenv.d3d.user_data = &cenv;

        GraphicsCapabilitiesHooks chooks{};
        chooks.user_data = &cenv;
        chooks.get_module_handle_a = [](const char* name, void* ud) -> void* {
            static_cast<CapsEnv*>(ud)->module_checked = name;
            return ud;
        };
        chooks.direct3d_create9 = [](std::uint32_t sdk, void* ud) -> Direct3D9* {
            assert(sdk == kD3dSdkVersion);
            auto* e = static_cast<CapsEnv*>(ud);
            return e->fail_create ? nullptr : &e->d3d;
        };
        chooks.get_last_error = [](void*) -> std::uint32_t { return 126u; };
        chooks.release_d3d9 = [](Direct3D9*, void* ud) {
            ++static_cast<CapsEnv*>(ud)->d3d_releases;
        };
        chooks.check_device_format = [](Direct3D9*, std::uint32_t, std::uint32_t, std::uint32_t,
                                        std::uint32_t usage, std::uint32_t rtype,
                                        std::uint32_t check_fmt, void* ud) -> std::int32_t {
            auto* e = static_cast<CapsEnv*>(ud);
            if (usage == kD3dUsageRenderTarget && rtype == kD3dRtypeSurface) {
                return e->fail_display_fmt ? -1 : 0;
            }
            if (usage == kD3dUsageRenderTarget && rtype == kD3dRtypeTexture) {
                if (check_fmt == kFormatL8 || check_fmt == kFormatA8 || check_fmt == kFormatL16 ||
                    check_fmt == kFormatR16F) {
                    return e->fail_intensity_fmt ? -1 : (check_fmt == kFormatR16F ? 0 : -1);
                }
                if (check_fmt == kFormatA8L8 || check_fmt == kFormatG16R16 || check_fmt == kFormatA4L4) {
                    return e->fail_ia_fmt ? -1 : (check_fmt == kFormatG16R16 ? 0 : -1);
                }
                if (check_fmt == kFormatA8R8G8B8 && e->fail_intensity_fmt) return -1;
                if (check_fmt == kFormatA8R8G8B8 || check_fmt == kFormatA16B16G16R16 ||
                    check_fmt == kFormatA4R4G4B4 || check_fmt == kFormatA2B10G10R10 ||
                    check_fmt == kFormatA2R10G10B10) {
                    return e->fail_argb_fmt ? -1 : 0;
                }
            }
            if (usage == kD3dUsageDepthStencil && rtype == kD3dRtypeSurface) {
                return e->fail_depth_fmt ? -1 : 0;
            }
            return -1;
        };
        chooks.check_depth_stencil_match = [](Direct3D9*, std::uint32_t, std::uint32_t,
                                              std::uint32_t, std::uint32_t, std::uint32_t,
                                              void* ud) -> std::int32_t {
            return static_cast<CapsEnv*>(ud)->fail_depth_fmt ? -1 : 0;
        };
        chooks.get_device_caps = [](Direct3D9*, std::uint32_t, std::uint32_t,
                                    GraphicsCapabilitiesState& out, void* ud) -> std::int32_t {
            auto* e = static_cast<CapsEnv*>(ud);
            if (e->fail_caps) return -2;
            out.dev_caps_9c = e->dev_caps;
            out.max_anisotropy_ec = e->max_aniso;
            return 0;
        };
        chooks.check_minimum_caps_hook = [](GraphicsCapabilitiesState&, std::uint8_t* sw,
                                            void* ud) -> bool {
            *sw = static_cast<CapsEnv*>(ud)->force_sw_vs ? 1u : 0u;
            return true;
        };
        chooks.enumerate_display_modes_hook = [](GraphicsCapabilitiesState& st, std::uint32_t,
                                                 std::uint32_t, std::uint32_t, std::uint32_t,
                                                 std::uint32_t, void*) -> bool {
            st.modes_27c.push_back(DisplayMode{1920u, 1080u, {}});
            return true;
        };
        chooks.error_format_hooks.lookup_error_text = [](std::int32_t, void*) -> const char* {
            return "MOCK_ERR";
        };

        // Happy path (32-bit, HW+PURE, effect enabled, anisotropy clamped 16 -> 8, MSAA=4 preserved).
        GraphicsCapabilitiesState st{};
        st.max_anisotropy_9a4 = 16u;
        st.multisample_type_200 = 4u;
        st.effect_enabled_4bc = 1u;
        assert(probe_graphics_capabilities(st, chooks));
        assert(cenv.module_checked == "d3d9.dll");
        assert(st.backbuffer_format_1c0 == kFormatX8R8G8B8);
        assert(st.intensity_format_1f0 == kFormatR16F);
        assert(st.intensity_alpha_format_1f4 == kFormatG16R16);
        assert(st.colour_format_1f8 == kFormatA8R8G8B8);
        assert(st.depth_format_1e0 == kFormatD24S8 && st.has_stencil_208 == 1u);
        assert(st.max_anisotropy_9a4 == 8u);
        assert(st.multisample_type_200 == 4u && cenv.msaa_checks == 4);
        assert(st.effect_format_1fc == kFormatR32F);
        assert(st.behavior_flags_1b4 ==
               (kD3dCreateHardwareVertexProcessing | kD3dCreatePureDevice));
        assert(st.backbuffer_count_1c4 == 1u && st.swap_effect_1d0 == kD3dSwapEffectDiscard);
        assert(st.enable_auto_depth_stencil_1dc == 0u && st.presentation_interval_1ec == 0u);

        // 16-bit preference + force_sw_vs + MSAA failure on depth clears multisample_type_200.
        GraphicsCapabilitiesState st16{};
        st16.prefer_16bit_4be = 1u;
        st16.multisample_type_200 = 4u;
        cenv.force_sw_vs = true;
        cenv.fail_msaa_windowed_depth = false;
        assert(probe_graphics_capabilities(st16, chooks));
        assert(st16.backbuffer_format_1c0 == kFormatR5G6B5);
        assert(st16.depth_format_1e0 == kFormatD16 && st16.has_stencil_208 == 0u);
        assert(st16.behavior_flags_1b4 == kD3dCreateSoftwareVertexProcessing);

        // MSAA failure clears multisample_type_200 to 0.
        GraphicsCapabilitiesState st_msaa{};
        st_msaa.multisample_type_200 = 4u;
        cenv.force_sw_vs = false;
        cenv.dev_caps = kD3dDevCapsHwTransformAndLight;
        cenv.fail_msaa_windowed_depth = true;
        assert(probe_graphics_capabilities(st_msaa, chooks));
        assert(st_msaa.multisample_type_200 == 0u);
        assert(st_msaa.behavior_flags_1b4 == kD3dCreateHardwareVertexProcessing);

        // Failure paths: Direct3DCreate9 null -> error message, no release.
        cenv.fail_create = true;
        GraphicsCapabilitiesState st_fail{};
        assert(!probe_graphics_capabilities(st_fail, chooks));
        assert(st_fail.error_54.find("Direct3DCreate9() failed. Error: ") == 0u);
        assert(cenv.d3d_releases == 0);
        cenv.fail_create = false;

        // Failure path: depth buffer format missing -> releases d3d9_70 and nulls it.
        cenv.fail_depth_fmt = true;
        GraphicsCapabilitiesState st_depth_fail{};
        assert(!probe_graphics_capabilities(st_depth_fail, chooks));
        assert(st_depth_fail.error_54 == "Could not find an appropriate depth buffer format");
        assert(st_depth_fail.d3d9_70 == nullptr && cenv.d3d_releases == 1);
        cenv.fail_depth_fmt = false;
    }

    // 97. create_vertex_declarations (Decomp/native/vertex_declarations.S, VA 0x4a3a40).
    {
        struct DeclEnv {
            int fail_at = -1;
            int created = 0;
            int destroyed = 0;
            ComResource decls[kVertexDeclarationCount]{};
        } denv;

        VertexDeclarationsHooks dhooks{};
        dhooks.user_data = &denv;
        dhooks.create_vertex_declaration = [](GraphicsDevice*, const VertexElement9* elems,
                                              ComResource** out_decl, void* ud) -> std::int32_t {
            auto* e = static_cast<DeclEnv*>(ud);
            assert(elems != nullptr);
            if (e->created == e->fail_at) {
                return -1;
            }
            *out_decl = &e->decls[e->created];
            ++e->created;
            return 0;
        };
        dhooks.destroy_device_hook = [](VertexDeclarationsState&, void* ud) {
            ++static_cast<DeclEnv*>(ud)->destroyed;
        };
        dhooks.error_hooks.lookup_error_text = [](std::int32_t, void*) -> const char* {
            return "D3DERR_INVALIDCALL";
        };

        VertexDeclarationsState vst{};
        assert(create_vertex_declarations(vst, dhooks));
        assert(denv.created == static_cast<int>(kVertexDeclarationCount) && denv.destroyed == 0);
        assert(vst.strides_31c[0] == 0x0cu);
        assert(vst.strides_31c[8] == 0x2cu);
        assert(vst.strides_31c[31] == 0x3cu);
        assert(vst.strides_31c[32] == 0x30u);
        // Verify terminator on every declaration table.
        for (std::size_t i = 0; i < kVertexDeclarationCount; ++i) {
            const VertexElement9* elems = get_vertex_declaration_elements(i);
            assert(elems != nullptr);
            std::size_t n = 0;
            while (elems[n].stream != 0xffu) {
                ++n;
                assert(n < 10u);
            }
            assert(elems[n].type == 17u);
            assert(vst.declarations_298[i] == &denv.decls[i]);
        }
        assert(get_vertex_declaration_elements(kVertexDeclarationCount) == nullptr);

        // Failure at index 5 formats error and invokes destroy_device_hook.
        denv.fail_at = 5;
        denv.created = 0;
        VertexDeclarationsState vst_fail{};
        assert(!create_vertex_declarations(vst_fail, dhooks));
        assert(denv.created == 5 && denv.destroyed == 1);
        assert(vst_fail.error_54 == "CreateVertexDeclaration() failed. Error: D3DERR_INVALIDCALL");
    }

    // 98. create_graphics_device (Decomp/native/device_create.S, VA 0x4a3630).
    {
        struct DevCreateEnv {
            int create_attempts = 0;
            bool fail_first_create = true;
            bool allow_fallback_change = true;
            int fail_tex_index = -1; // 0=blank, 1=font, 2=backing
            int tex_calls = 0;
            std::uint32_t last_pool = 99u;
            int add_ref_calls = 0;
            int destroy_calls = 0;
            std::vector<int> stage_order;
            D3dDisplayModeEx seen_fs_mode{};
            bool saw_fs_mode = false;
            GraphicsDevice dev{};
            GraphicsDeviceVtable dev_vt{};
            ComResource textures[3]{};
        } env;

        env.dev_vt.add_ref = [](GraphicsDevice* self) -> std::uint32_t {
            ++static_cast<DevCreateEnv*>(self->user_data)->add_ref_calls;
            return 2u;
        };
        env.dev.vtable = &env.dev_vt;
        env.dev.user_data = &env;

        GraphicsDeviceCreateHooks hooks{};
        hooks.user_data = &env;
        hooks.create_device_ex = [](Direct3D9*, std::uint32_t, std::uint32_t, std::uint32_t hwnd,
                                    std::uint32_t, PresentParameters56*, D3dDisplayModeEx* fs_mode,
                                    GraphicsDevice** out_ex, void* ud) -> std::int32_t {
            assert(hwnd == 0x1234u);
            auto* e = static_cast<DevCreateEnv*>(ud);
            ++e->create_attempts;
            if (fs_mode != nullptr) {
                e->saw_fs_mode = true;
                e->seen_fs_mode = *fs_mode;
            }
            if (e->fail_first_create && e->create_attempts == 1) {
                return -1;
            }
            *out_ex = &e->dev;
            return 0;
        };
        hooks.set_viewport_size = [](GraphicsDeviceCreateState& st, std::uint32_t w, std::uint32_t h,
                                     void* ud) {
            assert(w == kFallbackViewportWidth && h == kFallbackViewportHeight);
            if (static_cast<DevCreateEnv*>(ud)->allow_fallback_change) {
                st.present_params.backbuffer_width = w;
                st.present_params.backbuffer_height = h;
                st.present_params.windowed = 1u;
            }
        };
        hooks.build_presentation_parameters = [](GraphicsDeviceCreateState&, void*) {};
        hooks.create_colour_targets_hook = [](GraphicsDeviceCreateState&, void* ud) -> bool {
            static_cast<DevCreateEnv*>(ud)->stage_order.push_back(1);
            return true;
        };
        hooks.create_effect_target_hook = [](GraphicsDeviceCreateState&, void* ud) -> bool {
            static_cast<DevCreateEnv*>(ud)->stage_order.push_back(2);
            return true;
        };
        hooks.allocate_scratch = [](ScratchBuffer&, GraphicsDevice*, std::uint8_t dyn,
                                    std::uint32_t vb, std::uint32_t ic, void* ud) -> std::int32_t {
            assert(dyn == 1u && vb == kScratchVertexBytes && ic == kScratchIndexCount);
            static_cast<DevCreateEnv*>(ud)->stage_order.push_back(3);
            return 0;
        };
        hooks.create_vertex_declarations_hook = [](GraphicsDeviceCreateState&, void* ud) -> bool {
            static_cast<DevCreateEnv*>(ud)->stage_order.push_back(4);
            return true;
        };
        hooks.create_texture_from_memory_ex = [](GraphicsDevice*, std::uint32_t va, std::uint32_t sz,
                                                 std::uint32_t w, std::uint32_t h, std::uint32_t mips,
                                                 std::uint32_t, std::uint32_t, std::uint32_t pool,
                                                 std::uint32_t filter, std::uint32_t mip_filter,
                                                 std::uint32_t, ComResource** out, void* ud) -> std::int32_t {
            assert(w == kD3dxDefaultNonPow2 && h == kD3dxDefaultNonPow2 && mips == 1u);
            assert(filter == kD3dxDefault && mip_filter == kD3dxDefault);
            auto* e = static_cast<DevCreateEnv*>(ud);
            e->last_pool = pool;
            const int idx = e->tex_calls++;
            if (idx == 0) assert(va == kEmbeddedBlankTextureVa && sz == kEmbeddedBlankTextureSize);
            if (idx == 1) assert(va == kEmbeddedDebugFontTextureVa && sz == kEmbeddedDebugFontTextureSize);
            if (idx == 2) assert(va == kEmbeddedDebugBackingTextureVa && sz == kEmbeddedDebugBackingTextureSize);
            if (idx == e->fail_tex_index) return -9;
            *out = &e->textures[idx];
            return 0;
        };
        hooks.create_queries_hook = [](GraphicsDeviceCreateState&, void* ud) {
            static_cast<DevCreateEnv*>(ud)->stage_order.push_back(5);
        };
        hooks.reset_defaults_hook = [](GraphicsDeviceCreateState&, void* ud) {
            static_cast<DevCreateEnv*>(ud)->stage_order.push_back(6);
        };
        hooks.destroy_device_hook = [](GraphicsDeviceCreateState&, void* ud) {
            ++static_cast<DevCreateEnv*>(ud)->destroy_calls;
        };
        hooks.error_hooks.lookup_error_text = [](std::int32_t, void*) -> const char* {
            return "E_FAIL";
        };

        Direct3D9 d3dex{};
        WindowState win{};
        win.primary_window = 0x1234u;
        GraphicsDeviceCreateState st{};
        st.d3d9ex_74 = &d3dex;
        st.flag_9e = 1u;
        st.fullscreen_4bf = 1u;
        st.present_params.backbuffer_width = 2560u;
        st.present_params.backbuffer_height = 1440u;
        st.present_params.backbuffer_format = kFormatX8R8G8B8;
        st.present_params.fullscreen_refresh_rate = 144u;
        st.present_params.windowed = 0u;

        // First CreateDeviceEx fails fullscreen -> retries 1280x720 windowed and succeeds with D3DPOOL_DEFAULT.
        assert(create_graphics_device(st, win, hooks));
        assert(env.create_attempts == 2 && env.saw_fs_mode);
        assert(env.seen_fs_mode.size == 24u && env.seen_fs_mode.width == 2560u &&
               env.seen_fs_mode.refresh_rate == 144u);
        assert(st.fullscreen_4bf == 0u && st.device_78 == &env.dev && env.add_ref_calls == 1);
        assert(env.last_pool == kD3dPoolDefault);
        assert(st.blank_texture_204 == &env.textures[0]);
        assert(st.debug_font_texture_28c == &env.textures[1]);
        assert(st.debug_backing_texture_290 == &env.textures[2]);
        assert(env.stage_order == std::vector<int>({1, 2, 3, 4, 5, 6}));

        // Embedded texture failure formats exact error message and calls destroy_device_hook.
        env.fail_first_create = false;
        env.fail_tex_index = 2;
        env.tex_calls = 0;
        env.destroy_calls = 0;
        GraphicsDeviceCreateState st_tex_fail{};
        st_tex_fail.d3d9ex_74 = &d3dex;
        st_tex_fail.flag_9e = 1u;
        st_tex_fail.present_params.windowed = 1u;
        assert(!create_graphics_device(st_tex_fail, win, hooks));
        assert(st_tex_fail.error_54 ==
               "D3DXCreateTextureFromFileInMemoryEx(debug backing) failed Error: E_FAIL");
        assert(env.destroy_calls == 1);

        // Unchanged fallback params do not recurse infinitely; fail with CreateDevice() message.
        env.fail_first_create = true;
        env.allow_fallback_change = false;
        env.create_attempts = 0;
        env.destroy_calls = 0;
        GraphicsDeviceCreateState st_no_change{};
        st_no_change.d3d9ex_74 = &d3dex;
        st_no_change.present_params.windowed = 1u;
        assert(!create_graphics_device(st_no_change, win, hooks));
        assert(env.create_attempts == 1 && env.destroy_calls == 1);
        assert(st_no_change.error_54 == "CreateDevice() failed. Error: E_FAIL");
    }

    // 99. startup_graphics (Decomp/native/graphics_startup.S, VA 0x4a0480).
    {
        struct StartupEnv {
            int event_calls = 0;
            int fail_event_at = -1;
            bool fail_caps = false;
            bool fail_window = false;
            bool fail_device = false;
            bool fail_shaders = false;
            int add_ref_calls = 0;
            int release_calls = 0;
            int flush_calls = 0;
            int cleanup_win_calls = 0;
            int destroy_dev_calls = 0;
            int frame_interval_calls = 0;
            std::string shown_message;
            GraphicsShutdownVector vec18{};
            int shader_mgr_dummy = 0;
            GraphicsManagerState mgr_0c{};
            int obj_00_dummy = 0;
            ShutdownBufferRecords bufs_70{};
            int obj_10_dummy = 0;
            WindowState win_28{};
            GraphicsDevice dev{};
            GraphicsDeviceVtable dev_vt{};
        } senv;

        senv.dev_vt.add_ref = [](GraphicsDevice* self) -> std::uint32_t {
            ++static_cast<StartupEnv*>(self->user_data)->add_ref_calls;
            return 2u;
        };
        senv.dev_vt.release = [](GraphicsDevice* self) -> std::uint32_t {
            ++static_cast<StartupEnv*>(self->user_data)->release_calls;
            return 1u;
        };
        senv.dev.vtable = &senv.dev_vt;
        senv.dev.user_data = &senv;

        GraphicsStartupHooks shooks{};
        shooks.user_data = &senv;
        shooks.create_event = [](std::int32_t, std::int32_t, void* ud) -> std::uint32_t {
            auto* e = static_cast<StartupEnv*>(ud);
            const int idx = e->event_calls++;
            return (idx == e->fail_event_at) ? 0u : static_cast<std::uint32_t>(0x100 + idx);
        };
        shooks.allocate_vector_bfcd18 = [](std::uint32_t cap, void* ud) -> GraphicsShutdownVector* {
            assert(cap == kGraphicsStartupVectorReserveCount);
            return &static_cast<StartupEnv*>(ud)->vec18;
        };
        shooks.create_shader_manager_bfcd04 = [](void* ud) -> void* {
            return &static_cast<StartupEnv*>(ud)->shader_mgr_dummy;
        };
        shooks.create_manager_bfcd0c = [](void* ud) -> GraphicsManagerState* {
            return &static_cast<StartupEnv*>(ud)->mgr_0c;
        };
        shooks.create_object_bfcd00 = [](void* ud) -> void* {
            return &static_cast<StartupEnv*>(ud)->obj_00_dummy;
        };
        shooks.allocate_shutdown_buffers_bfcc70 = [](void* ud) -> ShutdownBufferRecords* {
            return &static_cast<StartupEnv*>(ud)->bufs_70;
        };
        shooks.create_object_bfcd10 = [](void* ud) -> void* {
            return &static_cast<StartupEnv*>(ud)->obj_10_dummy;
        };
        shooks.probe_capabilities = [](GraphicsStartupState& st, void* ud) -> bool {
            if (static_cast<StartupEnv*>(ud)->fail_caps) {
                st.error_54 = "Caps failed";
                return false;
            }
            return true;
        };
        shooks.allocate_window_bfcc28 = [](void* ud) -> WindowState* {
            return &static_cast<StartupEnv*>(ud)->win_28;
        };
        shooks.set_viewport_size = [](GraphicsStartupState& st, std::uint32_t w, std::uint32_t h, void*) {
            st.requested_width_48c = w;
            st.requested_height_490 = h;
            st.backbuffer_width_1b8 = w;
            st.backbuffer_height_1bc = h;
        };
        shooks.get_localized_title = [](void*) -> const char16_t* { return u"Riff Racer"; };
        shooks.create_primary_window = [](WindowState*, std::uint32_t, std::int32_t, std::int32_t,
                                          std::uint32_t w, std::uint32_t h, std::uint8_t,
                                          const char16_t* title, std::int32_t, void* ud) -> bool {
            assert(w == 1280u && h == 720u && std::u16string(title) == u"Riff Racer");
            return !static_cast<StartupEnv*>(ud)->fail_window;
        };
        shooks.create_device = [](GraphicsStartupState& st, void* ud) -> bool {
            auto* e = static_cast<StartupEnv*>(ud);
            if (e->fail_device) {
                st.error_54 = "Device failed";
                return false;
            }
            st.device_78 = &e->dev;
            return true;
        };
        shooks.cleanup_window = [](WindowState*, void* ud) {
            ++static_cast<StartupEnv*>(ud)->cleanup_win_calls;
        };
        shooks.destroy_device = [](GraphicsStartupState&, void* ud) {
            ++static_cast<StartupEnv*>(ud)->destroy_dev_calls;
        };
        shooks.get_current_thread_id = [](void*) -> std::uint32_t { return 0x4321u; };
        shooks.setup_shaders = [](void*, void* ud) -> bool {
            return !static_cast<StartupEnv*>(ud)->fail_shaders;
        };
        shooks.flush_worker_resources = [](GraphicsStartupState& st, void* ud) {
            assert(st.flushing_414 == 1u);
            ++static_cast<StartupEnv*>(ud)->flush_calls;
        };
        shooks.measure_frame_interval = [](GraphicsStartupState&, void* ud) {
            ++static_cast<StartupEnv*>(ud)->frame_interval_calls;
        };
        shooks.query_performance_counter = [](std::int64_t* out, void*) -> std::int32_t {
            *out = 0x000000123456789aLL;
            return 1;
        };
        shooks.show_startup_message = [](const std::string& msg, void* ud) {
            static_cast<StartupEnv*>(ud)->shown_message = msg;
        };

        // Full happy path.
        GraphicsStartupState st{};
        GraphicsStartupGlobals gl{};
        assert(startup_graphics(st, gl, 0x10u, "-window", 5, shooks));
        assert(st.handles_458[0] == 0x100u && st.handles_458[2] == 0x101u);
        assert(st.handles_458[1] == 0x102u && st.handles_458[3] == 0x103u);
        assert(gl.manager_bfcd0c == &senv.mgr_0c && senv.mgr_0c.vtable == kGraphicsManagerVtable);
        assert(senv.mgr_0c.dims.base_width == 1280 && senv.mgr_0c.dims.base_height == 720);
        assert(gl.window_bfcc28 == &senv.win_28 && gl.window_active_2a == 1u);
        assert(st.worker_device_3a0 == &senv.dev && st.worker_thread_id_3a4 == 0x4321u);
        assert(senv.add_ref_calls == 1 && senv.frame_interval_calls == 1);
        assert(st.startup_qpc_low_4c0 == 0x3456789au && st.shutting_down_50 == 0u);

        // Shader setup failure flushes worker, releases worker_device_3a0, cleans window, destroys device, shows dialog.
        senv.event_calls = 0;
        senv.fail_shaders = true;
        senv.add_ref_calls = 0;
        senv.release_calls = 0;
        senv.flush_calls = 0;
        senv.cleanup_win_calls = 0;
        senv.destroy_dev_calls = 0;
        senv.shown_message.clear();
        GraphicsStartupState st_shfail{};
        assert(!startup_graphics(st_shfail, gl, 0x10u, "", 5, shooks));
        assert(senv.flush_calls == 1 && senv.release_calls == 1);
        assert(st_shfail.worker_device_3a0 == nullptr && st_shfail.flushing_414 == 0u);
        assert(senv.cleanup_win_calls == 1 && senv.destroy_dev_calls == 1);
        assert(senv.shown_message == "Failed to create basic vertex / pixel shaders");
        senv.fail_shaders = false;

        // CreateEvent failure on 2nd event shows "CreateEvent() failed.".
        senv.event_calls = 0;
        senv.fail_event_at = 1;
        senv.shown_message.clear();
        GraphicsStartupState st_evfail{};
        assert(!startup_graphics(st_evfail, gl, 0x10u, "", 5, shooks));
        assert(senv.shown_message == "CreateEvent() failed.");
    }

    // 100. update_model_viewer_overlay (Decomp/native/model_viewer_overlay_text.S, VA 0x43f800).
    {
        struct OverlayLine {
            std::int32_t x = 0;
            std::int32_t y = 0;
            std::int32_t colour = 0;
            std::string text;
        };
        struct OverlayEnv {
            bool model_loaded = true;
            std::uint32_t pressed_mask = 0u;
            int transform_calls = 0;
            int destroy_calls = 0;
            int color_calls = 0;
            int sphere_calls = 0;
            float last_radius = 0.0f;
            std::vector<OverlayLine> lines;
            ModelViewerOverlayDebugOutput out{};
            ModelViewerAnimationTrack track{};
            ModelViewerAnimationTrack* track_ptr = nullptr;
            ModelViewerAnimationResource anim{};
        } oenv;

        oenv.track.current_time_10 = 125.7f;
        oenv.track.frame_count_14 = 100u;
        oenv.track.paused_2a = 0u;
        oenv.track_ptr = &oenv.track;
        oenv.anim.ref_count = 1u;
        oenv.anim.tracks_begin = &oenv.track_ptr;
        oenv.anim.tracks_end = &oenv.track_ptr + 1;
        oenv.anim.user_data = &oenv;
        oenv.anim.destroy = [](ModelViewerAnimationResource* self, std::uint32_t flags) {
            assert(flags == 1u);
            ++static_cast<OverlayEnv*>(self->user_data)->destroy_calls;
        };

        oenv.out.user_data = &oenv;
        oenv.out.get_model_bounds = [](ModelViewerOverlayDebugOutput*, void*, float out_b[3],
                                       float*, std::uint32_t flag, void* ud) -> bool {
            assert(flag == 1u);
            auto* e = static_cast<OverlayEnv*>(ud);
            if (!e->model_loaded) return false;
            out_b[0] = 1.5f; out_b[1] = 2.0f; out_b[2] = 3.25f;
            return true;
        };
        oenv.out.print_line = [](ModelViewerOverlayDebugOutput*, std::int32_t x, std::int32_t y,
                                 std::int32_t col, const char* text, const char*, void* ud) {
            static_cast<OverlayEnv*>(ud)->lines.push_back({x, y, col, text});
        };

        ModelViewerOverlayHooks ohooks{};
        ohooks.user_data = &oenv;
        ohooks.get_debug_output = [](void* ud) -> ModelViewerOverlayDebugOutput* {
            return &static_cast<OverlayEnv*>(ud)->out;
        };
        ohooks.update_transform = [](ModelViewer&, void* ud) {
            ++static_cast<OverlayEnv*>(ud)->transform_calls;
        };
        ohooks.get_model_name = [](void*, void*) -> const char* { return "car_01"; };
        ohooks.acquire_animation = [](ModelViewerModel*, void* ud) -> ModelViewerAnimationResource* {
            auto* e = static_cast<OverlayEnv*>(ud);
            e->anim.ref_count = 1u;
            return &e->anim;
        };
        ohooks.controller_button_pressed = [](std::uint32_t idx, std::uint32_t mask, void* ud) -> bool {
            assert(idx == 0u);
            return (static_cast<OverlayEnv*>(ud)->pressed_mask & mask) != 0u;
        };
        ohooks.debug_draw_set_color = [](const float (&rgba)[4], void* ud) {
            assert(rgba[0] == 1.0f && rgba[1] == 0.0f && rgba[2] == 0.0f && rgba[3] == 1.0f);
            ++static_cast<OverlayEnv*>(ud)->color_calls;
        };
        ohooks.debug_draw_sphere = [](const float (&)[3], float radius, void* ud) {
            auto* e = static_cast<OverlayEnv*>(ud);
            ++e->sphere_calls;
            e->last_radius = radius;
        };

        // Create 70 bones so bone index 69 wraps to column 1 (x = 32, y = 5).
        std::vector<ModelViewerBoneEntry> bones(70u);
        std::snprintf(bones[0].name_04, sizeof(bones[0].name_04), "root_bone");
        std::snprintf(bones[69].name_04, sizeof(bones[69].name_04), "col2_bone");
        ModelViewerModel model{};
        ModelViewerOverlayState ost{};
        ost.model_08 = &model;
        ost.bones_begin_12c = bones.data();
        ost.bones_end_130 = bones.data() + bones.size();

        // Standard view + press button 0x4 (toggle bone names on).
        oenv.pressed_mask = kModelViewerBtnToggleBoneNames;
        update_model_viewer_overlay(ost, 16, 0.001f, ohooks);
        assert(oenv.transform_calls == 1 && oenv.destroy_calls == 1);
        assert(ost.viewer.elapsed > 0.0159f && ost.viewer.elapsed < 0.0161f);
        assert(ost.viewer.hide_diagnostics == 1u);
        assert(oenv.out.stats_mask_0c == 0u);
        assert(oenv.lines[0].text == "Model Viewer");
        assert(oenv.lines[1].text == "Model : car_01");
        assert(oenv.lines[6].text == "Frames: 0025 / 0100");
        assert(oenv.lines[7].text == "Bones : 0070");
        // Bone list was printed right after toggling hide_diagnostics to 1; verify column wrap at index 69.
        assert(oenv.lines.back().text == "col2_bone");
        assert(oenv.lines.back().x == 32 && oenv.lines.back().y == 5);

        // Press button 0x8 (toggle bone spheres on) and 0x10 (priority skips 0x10 because 0x8 matched first).
        oenv.lines.clear();
        oenv.pressed_mask = kModelViewerBtnToggleBones | kModelViewerBtnToggleRenderStats;
        update_model_viewer_overlay(ost, 32, 0.001f, ohooks);
        assert(ost.show_bones_139 == 1u && ost.show_render_stats_13a == 0u);
        assert(oenv.color_calls == 1 && oenv.sphere_calls == 70);
        assert(oenv.last_radius == kModelViewerBoneSphereRadius);

        // Press button 0x10 alone sets stats_mask_0c = 0xffff.
        oenv.pressed_mask = kModelViewerBtnToggleRenderStats;
        update_model_viewer_overlay(ost, 32, 0.001f, ohooks);
        assert(ost.show_render_stats_13a == 1u && oenv.out.stats_mask_0c == kModelViewerRenderStatsMask);

        // Press button 0x2 steps current_time_10 by +1.0f; button 0x1 toggles pause.
        oenv.pressed_mask = kModelViewerBtnStepFrame;
        update_model_viewer_overlay(ost, 10, 0.001f, ohooks);
        assert(oenv.track.current_time_10 > 126.6f && oenv.track.current_time_10 < 126.8f);
        oenv.pressed_mask = kModelViewerBtnTogglePause;
        update_model_viewer_overlay(ost, 10, 0.001f, ohooks);
        assert(oenv.track.paused_2a == 1u);

        // Unloaded model prints "Model not loaded".
        ost.viewer.hide_diagnostics = 0u;
        ost.show_bones_139 = 0u;
        oenv.model_loaded = false;
        oenv.pressed_mask = 0u;
        oenv.lines.clear();
        update_model_viewer_overlay(ost, 10, 0.001f, ohooks);
        assert(oenv.lines.size() >= 2u && oenv.lines[1].text == "Model not loaded");
    }

    // 101. device_release.S: release_graphics_device (VA 0x4a6330..0x4a6551)
    {
        struct RelLog {
            std::vector<std::string> events;
            GraphicsDeviceReleaseState* state = nullptr;
            ComResource* late_swap_target = nullptr;
        };
        RelLog rlog{};

        static const ComResourceVtable kTrackedComVt{
            [](ComResource* self) -> std::uint32_t {
                auto* pair = static_cast<std::pair<RelLog*, const char*>*>(self->user_data);
                pair->first->events.emplace_back(pair->second);
                // When +0x438 is released, mutate +0x434 to verify load-before-clear order.
                if (std::strcmp(pair->second, "rel_438") == 0 &&
                    pair->first->state != nullptr &&
                    pair->first->late_swap_target != nullptr) {
                    assert(pair->first->state->resources.resource_438 == self);
                    pair->first->state->resources.resource_434 = pair->first->late_swap_target;
                }
                return 0u;
            }
        };

        auto make_com = [&](std::pair<RelLog*, const char*>& tag) -> ComResource {
            return ComResource{&kTrackedComVt, &tag};
        };

        std::pair<RelLog*, const char*> t_q0{&rlog, "rel_q0_0"}, t_q1{&rlog, "rel_q0_2"},
            t_420{&rlog, "rel_420"}, t_424{&rlog, "rel_424"},
            t_428{&rlog, "rel_428"}, t_42c{&rlog, "rel_42c"},
            t_430{&rlog, "rel_430"}, t_434_old{&rlog, "rel_434_old"},
            t_434_new{&rlog, "rel_434_new"}, t_438{&rlog, "rel_438"},
            t_43c{&rlog, "rel_43c"}, t_440{&rlog, "rel_440"},
            t_444{&rlog, "rel_444"}, t_448{&rlog, "rel_448"},
            t_214{&rlog, "rel_214"}, t_218{&rlog, "rel_218"}, t_21c{&rlog, "rel_21c"},
            t_078{&rlog, "rel_078_MUST_NOT_RUN"}, t_07c{&rlog, "rel_07c_MUST_NOT_RUN"};

        ComResource c_q0 = make_com(t_q0), c_q1 = make_com(t_q1),
                    c_420 = make_com(t_420), c_424 = make_com(t_424),
                    c_428 = make_com(t_428), c_42c = make_com(t_42c),
                    c_430 = make_com(t_430), c_434_old = make_com(t_434_old),
                    c_434_new = make_com(t_434_new), c_438 = make_com(t_438),
                    c_43c = make_com(t_43c), c_440 = make_com(t_440),
                    c_444 = make_com(t_444), c_448 = make_com(t_448),
                    c_214 = make_com(t_214), c_218 = make_com(t_218), c_21c = make_com(t_21c),
                    c_078 = make_com(t_078), c_07c = make_com(t_07c);

        static const GraphicsReleasableVtable kListenerVt{
            [](GraphicsReleasable* self) {
                auto* pair = static_cast<std::pair<RelLog*, const char*>*>(self->user_data);
                pair->first->events.emplace_back(pair->second);
            }
        };
        std::pair<RelLog*, const char*> tl0{&rlog, "listener_0"}, tl1{&rlog, "listener_1"},
            tmgr{&rlog, "manager_bfcd0c"};
        GraphicsReleasable l0{&kListenerVt, &tl0}, l1{&kListenerVt, &tl1},
            mgr{&kListenerVt, &tmgr};
        GraphicsReleasable* listeners[2] = {&l0, &l1};

        DeviceTextureCache tex_cache{};
        tex_cache.texture_cache[0] = 0x1111u;
        int lock_token = 0;

        GraphicsDeviceReleaseState dst{};
        dst.resources.resource_078 = &c_078;
        dst.resources.resource_07c = &c_07c; // Non-null => early return!
        dst.texture_cache = &tex_cache;
        dst.registered_begin_a78 = listeners;
        dst.registered_end_a7c = listeners + 2;
        dst.lock_a84 = &lock_token;
        dst.manager_bfcd0c = &mgr;

        GraphicsDeviceReleaseHooks dhooks{};
        dhooks.user_data = &rlog;
        dhooks.lock_hooks.user_data = &rlog;
        dhooks.lock_hooks.enter_lock = [](void* lock, void* ud) {
            assert(lock != nullptr);
            static_cast<RelLog*>(ud)->events.emplace_back("enter_lock");
        };
        dhooks.lock_hooks.leave_lock = [](void* lock, void* ud) {
            assert(lock != nullptr);
            static_cast<RelLog*>(ud)->events.emplace_back("leave_lock");
        };

        // Early return path when device_ex_7c is non-null.
        release_graphics_device(dst, dhooks);
        assert(rlog.events.empty());
        assert(tex_cache.texture_cache[0] == 0x1111u);
        assert(dst.device_lost_a74 == 0u);

        // Full release path when device_ex_7c is null.
        dst.resources.resource_07c = nullptr;
        dst.resources.queries_470[0][0] = &c_q0;
        dst.resources.queries_470[0][2] = &c_q1;
        dst.resources.resources_420[0] = &c_420;
        dst.resources.resources_420[1] = &c_424;
        dst.resources.resources_420[2] = &c_428;
        dst.resources.resources_420[3] = &c_42c;
        dst.resources.resource_430 = &c_430;
        dst.resources.resource_434 = &c_434_old;
        dst.resources.resource_438 = &c_438;
        dst.resources.resource_43c = &c_43c;
        dst.resources.resource_440 = &c_440;
        dst.resources.resource_444 = &c_444;
        dst.resources.resource_448 = &c_448;
        dst.resources.resource_214 = &c_214;
        dst.resources.resource_218 = &c_218;
        dst.resources.resource_21c = &c_21c;
        for (auto& w : dst.resources.state_220) {
            w = 0xdeadbeefu;
        }
        rlog.state = &dst;
        rlog.late_swap_target = &c_434_new;

        release_graphics_device(dst, dhooks);
        assert(tex_cache.texture_cache[0] == 0u);
        assert(dst.device_lost_a74 == 1u);
        assert(dst.resources.resource_078 == &c_078); // Core device untouched.
        assert(dst.resources.resource_430 == nullptr && dst.resources.resource_434 == nullptr);
        assert(dst.resources.resource_438 == nullptr && dst.resources.resource_444 == nullptr);
        assert(dst.resources.resource_214 == nullptr && dst.resources.resource_218 == nullptr);
        assert(dst.resources.resource_21c == nullptr);
        for (auto w : dst.resources.state_220) {
            assert(w == 0u);
        }
        const std::vector<std::string> expected_events{
            "enter_lock", "listener_0", "listener_1", "manager_bfcd0c",
            "rel_q0_2", "rel_q0_0",
            "rel_428", "rel_420", "rel_42c", "rel_424",
            "rel_430", "rel_438", "rel_434_new", "rel_440", "rel_43c", "rel_448", "rel_444",
            "rel_21c", "rel_218", "rel_214",
            "leave_lock"
        };
        assert(rlog.events == expected_events);
    }

    // 102. record24_reallocate.S: reallocate_record24_vector (VA 0x4b2840..0x4b28d0)
    {
        struct AllocLog {
            int alloc_calls = 0;
            int free_calls = 0;
            int fail_calls = 0;
            bool force_fail = false;
        };
        AllocLog alog{};
        GraphicsVectorHooks vhooks{};
        vhooks.user_data = &alog;
        vhooks.allocate = [](std::uint32_t bytes, void* ud) -> void* {
            auto* l = static_cast<AllocLog*>(ud);
            ++l->alloc_calls;
            return l->force_fail ? nullptr : ::operator new(bytes, std::nothrow);
        };
        vhooks.deallocate = [](void* ptr, void* ud) {
            ++static_cast<AllocLog*>(ud)->free_calls;
            ::operator delete(ptr);
        };
        vhooks.on_allocation_failure = [](void* ud) {
            ++static_cast<AllocLog*>(ud)->fail_calls;
        };

        Record24Vector vec{};
        reallocate_record24_vector(vec, 2u, vhooks);
        assert(alog.alloc_calls == 1 && alog.free_calls == 0 && alog.fail_calls == 0);
        assert(vec.begin != nullptr && vec.end == vec.begin);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 2u * kRecord24Stride);

        // Populate 2 distinct 24-byte records and grow to 5.
        for (std::uint8_t i = 0u; i < 48u; ++i) {
            vec.begin[i] = static_cast<std::uint8_t>(i + 10u);
        }
        vec.end = vec.begin + 2u * kRecord24Stride;
        reallocate_record24_vector(vec, 5u, vhooks);
        assert(alog.alloc_calls == 2 && alog.free_calls == 1);
        assert(static_cast<std::size_t>(vec.end - vec.begin) == 2u * kRecord24Stride);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 5u * kRecord24Stride);
        for (std::uint8_t i = 0u; i < 48u; ++i) {
            assert(vec.begin[i] == static_cast<std::uint8_t>(i + 10u));
        }

        // Allocation failure and overflow preserve existing vector.
        std::uint8_t* const saved_begin = vec.begin;
        alog.force_fail = true;
        reallocate_record24_vector(vec, 8u, vhooks);
        assert(alog.fail_calls == 1 && vec.begin == saved_begin);
        alog.force_fail = false;
        reallocate_record24_vector(vec, kRecord24MaxCount + 1u, vhooks);
        assert(alog.fail_calls == 2 && vec.begin == saved_begin);

        // Shrinking empty vector to capacity 0 frees storage without failing.
        vec.end = vec.begin;
        reallocate_record24_vector(vec, 0u, vhooks);
        assert(alog.free_calls == 2 && alog.fail_calls == 2);
        assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    }

    // 103. record24_ensure_spare.S: ensure_record24_spare (VA 0x4b28d0..0x4b2962)
    {
        struct SpareLog {
            int length_errors = 0;
            std::vector<std::uint32_t> realloc_caps;
        };
        SpareLog slog{};
        Record24VectorHooks rhooks{};
        rhooks.user_data = &slog;
        rhooks.length_error = [](const char* msg, void* ud) {
            assert(std::strcmp(msg, "vector<T> too long") == 0);
            ++static_cast<SpareLog*>(ud)->length_errors;
        };

        Record24Vector vec{};
        // 0 -> 1
        ensure_record24_spare(vec, 0u, rhooks);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 1u * kRecord24Stride);
        // Spare already exists -> no growth.
        std::uint8_t* const buf1 = vec.begin;
        ensure_record24_spare(vec, 0u, rhooks);
        assert(vec.begin == buf1);

        // Fill to 1 -> grows to 2 (1 + 0 < 2 => required 2).
        vec.end = vec.begin + 1u * kRecord24Stride;
        ensure_record24_spare(vec, 0u, rhooks);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 2u * kRecord24Stride);

        // Fill to 2 -> grows to 3 (2 + 1 = 3), fill to 3 -> grows to 4 (3 + 1 = 4), fill to 4 -> grows to 6 (4 + 2 = 6).
        vec.end = vec.begin + 2u * kRecord24Stride;
        ensure_record24_spare(vec, 0u, rhooks);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 3u * kRecord24Stride);
        vec.end = vec.begin + 3u * kRecord24Stride;
        ensure_record24_spare(vec, 0u, rhooks);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 4u * kRecord24Stride);
        vec.end = vec.begin + 4u * kRecord24Stride;
        ensure_record24_spare(vec, 0u, rhooks);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 6u * kRecord24Stride);
        ::operator delete(vec.begin);

        // Max-count overflow triggers length_error without reallocating.
        Record24Vector fake_max{};
        fake_max.begin = reinterpret_cast<std::uint8_t*>(static_cast<std::uintptr_t>(0x1000u));
        fake_max.end = fake_max.begin + static_cast<std::size_t>(kRecord24MaxCount) * kRecord24Stride;
        fake_max.capacity_end = fake_max.end;
        rhooks.reallocate_override = [](Record24Vector&, std::uint32_t cap, void* ud) {
            static_cast<SpareLog*>(ud)->realloc_caps.push_back(cap);
        };
        ensure_record24_spare(fake_max, 0u, rhooks);
        assert(slog.length_errors == 1 && slog.realloc_caps.empty());
    }

    // 104. record24_insert_range.S: insert_record24_range (VA 0x5433a0..0x5434ed)
    {
        auto make_rec24 = [](std::uint8_t tag) {
            std::array<std::uint8_t, kRecord24Stride> r{};
            for (std::size_t i = 0u; i < kRecord24Stride; ++i) {
                r[i] = static_cast<std::uint8_t>(tag + i);
            }
            return r;
        };

        auto rec_tag = [](const Record24Vector& v, std::size_t idx) -> std::uint8_t {
            return v.begin[idx * kRecord24Stride];
        };

        Record24Vector vec{};
        std::array<std::uint8_t, kRecord24Stride> empty_src[1]{};
        insert_record24_range(vec, vec.begin, empty_src, empty_src);
        assert(vec.begin == nullptr && vec.end == nullptr);

        // Reallocation path: insert [10, 20, 30] into empty vector.
        std::array<std::uint8_t, kRecord24Stride> initial[3] = {
            make_rec24(10u), make_rec24(20u), make_rec24(30u)
        };
        insert_record24_range(vec, vec.begin, initial, initial + 3);
        assert(static_cast<std::size_t>(vec.end - vec.begin) == 3u * kRecord24Stride);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 3u * kRecord24Stride);

        // Reallocation path inserting [15, 18] between 10 and 20 (required=5 > 3+1=4 => cap 5).
        std::array<std::uint8_t, kRecord24Stride> mid_ins[2] = {
            make_rec24(15u), make_rec24(18u)
        };
        insert_record24_range(vec, vec.begin + 1u * kRecord24Stride, mid_ins, mid_ins + 2);
        assert(static_cast<std::size_t>(vec.end - vec.begin) == 5u * kRecord24Stride);
        assert(static_cast<std::size_t>(vec.capacity_end - vec.begin) == 5u * kRecord24Stride);
        assert(rec_tag(vec, 0u) == 10u && rec_tag(vec, 1u) == 15u && rec_tag(vec, 2u) == 18u &&
               rec_tag(vec, 3u) == 20u && rec_tag(vec, 4u) == 30u);

        // Grow capacity to 10 so in-place append + rotate path runs without reallocating.
        reallocate_record24_vector(vec, 10u);
        std::uint8_t* const stable_buf = vec.begin;

        // In-place insert [1, 2] at begin (rotates existing 5 right).
        std::array<std::uint8_t, kRecord24Stride> front_ins[2] = {
            make_rec24(1u), make_rec24(2u)
        };
        insert_record24_range(vec, vec.begin, front_ins, front_ins + 2);
        assert(vec.begin == stable_buf);
        assert(static_cast<std::size_t>(vec.end - vec.begin) == 7u * kRecord24Stride);
        assert(rec_tag(vec, 0u) == 1u && rec_tag(vec, 1u) == 2u && rec_tag(vec, 2u) == 10u &&
               rec_tag(vec, 3u) == 15u && rec_tag(vec, 4u) == 18u && rec_tag(vec, 5u) == 20u &&
               rec_tag(vec, 6u) == 30u);

        // In-place insert [40] at end (no rotation).
        std::array<std::uint8_t, kRecord24Stride> tail_ins[1] = {make_rec24(40u)};
        insert_record24_range(vec, vec.end, tail_ins, tail_ins + 1);
        assert(vec.begin == stable_buf);
        assert(static_cast<std::size_t>(vec.end - vec.begin) == 8u * kRecord24Stride);
        assert(rec_tag(vec, 7u) == 40u);
        ::operator delete(vec.begin);

        // Overflow invokes length_error.
        int ins_len_err = 0;
        Record24VectorHooks ohooks{};
        ohooks.user_data = &ins_len_err;
        ohooks.length_error = [](const char*, void* ud) { ++*static_cast<int*>(ud); };
        Record24Vector max_vec{};
        max_vec.begin = reinterpret_cast<std::uint8_t*>(static_cast<std::uintptr_t>(0x2000u));
        max_vec.end = max_vec.begin + static_cast<std::size_t>(kRecord24MaxCount) * kRecord24Stride;
        max_vec.capacity_end = max_vec.end;
        insert_record24_range(max_vec, max_vec.end, tail_ins, tail_ins + 1, ohooks);
        assert(ins_len_err == 1);
    }

    // 105. resource_manager_flush.S: flush_texture_resource_manager (VA 0x542f80..0x5431ba)
    {
        struct FlushLog {
            std::vector<std::string> events;
            std::vector<std::uint32_t> ex_mips;
            std::vector<std::uint32_t> ex_pools;
            ComResource* cube_out = nullptr;
            ComResource* tex2d_out = nullptr;
        };
        FlushLog flog{};

        static const ComResourceVtable kFlushComVt{
            [](ComResource* self) -> std::uint32_t {
                auto* pair = static_cast<std::pair<FlushLog*, const char*>*>(self->user_data);
                pair->first->events.emplace_back(pair->second);
                return 0u;
            }
        };
        std::pair<FlushLog*, const char*> tc_obs_dedup{&flog, "rel_obsolete_dedup"},
            tc_obs_skip{&flog, "rel_obsolete_MUST_SKIP"},
            tc_queued{&flog, "rel_queued_com"},
            tc_cube{&flog, "cube_tex"}, tc_2d{&flog, "tex_2d"};
        ComResource c_obs_dedup{&kFlushComVt, &tc_obs_dedup},
                    c_obs_skip{&kFlushComVt, &tc_obs_skip},
                    c_queued{&kFlushComVt, &tc_queued},
                    c_cube{&kFlushComVt, &tc_cube},
                    c_2d{&kFlushComVt, &tc_2d};
        flog.cube_out = &c_cube;
        flog.tex2d_out = &c_2d;

        auto write_le32 = [](std::uint8_t* p, std::uint32_t v) {
            p[0] = static_cast<std::uint8_t>(v & 0xffu);
            p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
            p[2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
            p[3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
        };

        // Construct DDS cubemap header, DDS 2D header (mips=5), DDS 2D header (mips=0->1), PNG header.
        std::uint8_t dds_cube[0x80]{};
        write_le32(dds_cube, kDdsMagic);
        write_le32(dds_cube + 0x1cu, 4u);
        write_le32(dds_cube + 0x70u, kDdsCaps2CubeMap);

        std::uint8_t dds_2d[0x80]{};
        write_le32(dds_2d, kDdsMagic);
        write_le32(dds_2d + 0x1cu, 5u);

        std::uint8_t png_buf[16]{};
        write_le32(png_buf, kPngSignatureLo);
        write_le32(png_buf + 4u, kPngSignatureHi);

        TextureSlotTarget tgt_cube{}, tgt_2d{}, tgt_png{}, tgt_delay{}, tgt_skip{};
        int outer_tok = 0, inner_tok = 0;
        GraphicsDevice dummy_dev{}, dummy_dev_ex{};

        TextureResourceManagerState tmgr{};
        tmgr.device_00 = &dummy_dev;
        tmgr.outer_lock_20 = &outer_tok;
        tmgr.inner_lock_08 = &inner_tok;

        // Retained entry matching tgt_2d has its payload/delay cleared by dedup,
        // leaving obsolete_com to be released on this flush!
        tmgr.retained_records_68.push_back(
            TextureFlushRecord{&tgt_2d, &c_obs_dedup, dds_2d, sizeof(dds_2d), 3u, 0u});

        // Incoming entries: DDS cube, DDS 2D (replaces tgt_2d), PNG, delayed entry,
        // and payload+obsolete_com entry (must skip BOTH upload and COM release).
        tmgr.incoming_records_38.push_back(
            TextureFlushRecord{&tgt_cube, nullptr, dds_cube, sizeof(dds_cube), 0u, 0u});
        tmgr.incoming_records_38.push_back(
            TextureFlushRecord{&tgt_2d, nullptr, dds_2d, sizeof(dds_2d), 0u, 0u});
        tmgr.incoming_records_38.push_back(
            TextureFlushRecord{&tgt_png, nullptr, png_buf, sizeof(png_buf), 0u, 0u});
        tmgr.incoming_records_38.push_back(
            TextureFlushRecord{&tgt_delay, nullptr, png_buf, sizeof(png_buf), 2u, 0u});
        tmgr.incoming_records_38.push_back(
            TextureFlushRecord{&tgt_skip, &c_obs_skip, png_buf, sizeof(png_buf), 0u, 0u});
        tmgr.incoming_releases_44.push_back(&c_queued);

        TextureResourceFlushHooks fhooks{};
        fhooks.user_data = &flog;
        fhooks.lock_hooks.user_data = &flog;
        fhooks.lock_hooks.enter_lock = [](void* lock, void* ud) {
            auto* l = static_cast<FlushLog*>(ud);
            l->events.emplace_back(lock != nullptr ? "enter" : "enter_null");
        };
        fhooks.lock_hooks.leave_lock = [](void* lock, void* ud) {
            auto* l = static_cast<FlushLog*>(ud);
            l->events.emplace_back(lock != nullptr ? "leave" : "leave_null");
        };
        fhooks.create_cube_texture_from_memory =
            [](GraphicsDevice*, const void*, std::uint32_t sz, ComResource** out, void* ud) -> std::int32_t {
            assert(sz == sizeof(dds_cube));
            auto* l = static_cast<FlushLog*>(ud);
            l->events.emplace_back("create_cube");
            *out = l->cube_out;
            return 0;
        };
        fhooks.create_texture_from_memory_ex =
            [](GraphicsDevice*, const void*, std::uint32_t, std::uint32_t w, std::uint32_t h,
               std::uint32_t mips, std::uint32_t usage, std::uint32_t fmt, std::uint32_t pool,
               std::uint32_t flt, std::uint32_t mflt, std::uint32_t ckey, void* sinfo, void* pal,
               ComResource** out, void* ud) -> std::int32_t {
            assert(w == kD3dxDefaultNonPow2 && h == kD3dxDefaultNonPow2);
            assert(usage == 0u && fmt == 0u && flt == kD3dxDefault && mflt == kD3dxDefault);
            assert(ckey == 0u && sinfo == nullptr && pal == nullptr);
            auto* l = static_cast<FlushLog*>(ud);
            l->events.emplace_back("create_tex_ex");
            l->ex_mips.push_back(mips);
            l->ex_pools.push_back(pool);
            *out = l->tex2d_out;
            return 0;
        };

        flush_texture_resource_manager(tmgr, fhooks);
        assert(tgt_cube.texture_08 == &c_cube);
        assert(tgt_2d.texture_08 == &c_2d);
        assert(tgt_png.texture_08 == &c_2d);
        assert(tgt_delay.texture_08 == nullptr);
        assert(tgt_skip.texture_08 == nullptr);
        assert(tmgr.active_records_50.empty() && tmgr.active_releases_5c.empty());
        assert(tmgr.incoming_records_38.empty() && tmgr.incoming_releases_44.empty());
        assert(tmgr.retained_records_68.size() == 1u);
        assert(tmgr.retained_records_68[0].target == &tgt_delay);
        assert(tmgr.retained_records_68[0].delay_frames == 1u);
        assert((flog.ex_mips == std::vector<std::uint32_t>{5u, 1u}));
        assert((flog.ex_pools == std::vector<std::uint32_t>{kD3dPoolManaged, kD3dPoolManaged}));
        const std::vector<std::string> expected_flush{
            "enter", "enter", "leave",
            "create_cube", "create_tex_ex", "create_tex_ex",
            "rel_obsolete_dedup", "rel_queued_com",
            "leave"
        };
        assert(flog.events == expected_flush);

        // Second flush with graphics_device_ex_7c non-null selects D3DPOOL_DEFAULT (0),
        // and shutting_down_74 = 1 suppresses uploads while still clearing active queues.
        tmgr.graphics_device_ex_7c = &dummy_dev_ex;
        write_le32(dds_2d + 0x1cu, 0u); // mip count 0 -> clamped to 1
        tmgr.incoming_records_38.push_back(
            TextureFlushRecord{&tgt_2d, nullptr, dds_2d, sizeof(dds_2d), 0u, 0u});
        flog.ex_mips.clear();
        flog.ex_pools.clear();
        flush_texture_resource_manager(tmgr, fhooks);
        assert((flog.ex_mips == std::vector<std::uint32_t>{1u}));
        assert((flog.ex_pools == std::vector<std::uint32_t>{kD3dPoolDefault}));

        tmgr.shutting_down_74 = 1u;
        flog.ex_mips.clear();
        tmgr.incoming_records_38.push_back(
            TextureFlushRecord{&tgt_png, nullptr, png_buf, sizeof(png_buf), 0u, 0u});
        flush_texture_resource_manager(tmgr, fhooks);
        assert(flog.ex_mips.empty());
    }

    // 106. eadb_setup.S: setup_eadb_model (VA 0x5249a0)
    {
        auto write_le32 = [](std::uint8_t* p, std::uint32_t v) {
            p[0] = static_cast<std::uint8_t>(v & 0xffu);
            p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
            p[2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
            p[3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
        };
        auto write_le_f32 = [&](std::uint8_t* p, float f) {
            std::uint32_t bits = 0u;
            std::memcpy(&bits, &f, sizeof(bits));
            write_le32(p, bits);
        };

        std::uint8_t raw[0x200]{};
        EadbModelState model{};
        model.raw_data_3c = raw;

        // Invalid magic clears header_44 and returns false.
        write_le32(raw + 0x00u, 0x12345678u);
        write_le32(raw + 0x04u, kEadbVersion);
        assert(!setup_eadb_model(model));
        assert(model.header_44 == nullptr);

        // Invalid version clears header_44 and returns false.
        write_le32(raw + 0x00u, kEadbMagic);
        write_le32(raw + 0x04u, 0x25u);
        assert(!setup_eadb_model(model));
        assert(model.header_44 == nullptr);

        // Valid magic/version but zero count_0c / count_18 / count_14 returns false
        // while preserving header_44 == raw_data_3c.
        write_le32(raw + 0x04u, kEadbVersion);
        write_le32(raw + 0x0cu, 0u);
        write_le32(raw + 0x14u, 17u);
        write_le32(raw + 0x18u, 2u);
        assert(!setup_eadb_model(model));
        assert(model.header_44 == raw);

        write_le32(raw + 0x0cu, 3u);
        write_le32(raw + 0x18u, 0u);
        assert(!setup_eadb_model(model));
        assert(model.header_44 == raw);

        write_le32(raw + 0x18u, 2u);
        write_le32(raw + 0x14u, 0u);
        assert(!setup_eadb_model(model));
        assert(model.header_44 == raw);

        // Full valid setup with optional_count_10 != 0.
        write_le32(raw + 0x10u, 1u);
        write_le32(raw + 0x14u, 17u); // bitset_bytes = (17 >> 3) + 1 = 3
        write_le32(raw + 0x44u, 0x80u);
        write_le32(raw + 0x48u, 0x90u);
        write_le32(raw + 0x4cu, 0xa0u);
        write_le32(raw + 0x54u, 0xb0u);
        write_le32(raw + 0x58u, 0xc0u);
        write_le32(raw + 0x5cu, 0xd0u);
        write_le32(raw + 0x60u, 0xe0u);
        write_le_f32(raw + 0x64u, 6.0f);  // half = 3
        write_le_f32(raw + 0x68u, 8.0f);  // half = 4
        write_le_f32(raw + 0x6cu, 24.0f); // half = 12 => radius = sqrt(9+16+144) = 13.0f
        write_le32(raw + 0x7cu, 0xcafebabeu);

        std::uint8_t bitset_backing[8]{};
        std::size_t requested_bytes = 0u;
        EadbSetupHooks ehooks{};
        ehooks.user_data = &bitset_backing;
        struct EadbCtx {
            std::uint8_t* buf = nullptr;
            std::size_t bytes = 0u;
        };
        EadbCtx ectx{bitset_backing, 0u};
        ehooks.user_data = &ectx;
        ehooks.allocate_bytes = [](std::size_t bytes, void* ud) -> void* {
            auto* c = static_cast<EadbCtx*>(ud);
            c->bytes = bytes;
            return c->buf;
        };

        assert(setup_eadb_model(model, ehooks));
        requested_bytes = ectx.bytes;
        assert(requested_bytes == 3u);
        assert(model.header_44 == raw);
        assert(model.section_48 == raw + 0x80u);
        assert(model.optional_section_4c == raw + 0x90u);
        assert(model.section_50 == raw + 0xb0u);
        assert(model.section_54 == raw + 0xa0u);
        assert(model.section_58 == raw + 0xc0u);
        assert(model.section_5c == raw + 0xd0u);
        assert(model.section_60 == raw + 0xe0u);
        assert(model.visibility_bits_64 == bitset_backing);
        assert(bitset_backing[0] == 0xffu && bitset_backing[1] == 0xffu &&
               bitset_backing[2] == 0xffu && bitset_backing[3] == 0x00u);
        assert(model.field_68 == 0xcafebabeu);
        assert(model.bounding_radius_6c == 13.0f);

        // When optional_count_10 == 0, optional_section_4c must be cleared to nullptr.
        write_le32(raw + 0x10u, 0u);
        assert(setup_eadb_model(model, ehooks));
        assert(model.optional_section_4c == nullptr);
    }

    // 107. shader_setup.S: get_shader_setup_descriptor & setup_shaders (VA 0x52db30..0x52f4bb)
    {
        assert(get_shader_setup_descriptor(kShaderSetupCount) == nullptr);
        assert(get_shader_setup_descriptor(0u) != nullptr);
        assert(get_shader_setup_descriptor(0u)->slot_index == 0u);
        assert(get_shader_setup_descriptor(0u)->vertex_bytecode_va == 0x009e97c0u);
        assert(get_shader_setup_descriptor(0u)->pixel_bytecode_va == 0x009a67c0u);
        // Non-sequential jump at call index 10..12 verified against shader_setup.S.
        assert(get_shader_setup_descriptor(10u)->slot_index == 202u);
        assert(get_shader_setup_descriptor(10u)->vertex_bytecode_va == 0x009dc570u);
        assert(get_shader_setup_descriptor(10u)->pixel_bytecode_va == 0x009e1bc8u);
        assert(get_shader_setup_descriptor(11u)->slot_index == 203u);
        assert(get_shader_setup_descriptor(12u)->slot_index == 10u);
        assert(get_shader_setup_descriptor(224u)->slot_index == 214u);
        assert(get_shader_setup_descriptor(224u)->vertex_bytecode_va == 0x009b5370u);
        assert(get_shader_setup_descriptor(224u)->pixel_bytecode_va == 0x009a1a70u);

        bool seen_slots[kShaderSetupCount]{};
        for (std::size_t i = 0; i < kShaderSetupCount; ++i) {
            const ShaderSetupDescriptor* d = get_shader_setup_descriptor(i);
            assert(d != nullptr && d->slot_index < kShaderSetupCount);
            assert(!seen_slots[d->slot_index]);
            seen_slots[d->slot_index] = true;
        }

        // Success path: all 225 calls succeed -> finalize_shaders invoked, release not invoked.
        struct SetupEnv {
            std::size_t call_count = 0u;
            std::size_t fail_at_call = kShaderSetupCount;
            std::uint32_t finalize_calls = 0u;
            std::uint32_t com_releases = 0u;
            ComResource dummy_com{};
        };
        static const ComResourceVtable kSetupComVt{
            [](ComResource* self) -> std::uint32_t {
                ++static_cast<SetupEnv*>(self->user_data)->com_releases;
                return 0u;
            }
        };

        SetupEnv senv{};
        senv.dummy_com = ComResource{&kSetupComVt, &senv};
        ShaderManager mgr{};
        ShaderSetupHooks shooks{};
        shooks.user_data = &senv;
        shooks.create_pair_override = [](ShaderRecord& rec,
                                         std::uint32_t slot_index,
                                         std::uint32_t vs_va,
                                         std::uint32_t ps_va,
                                         void* ud) -> bool {
            auto* e = static_cast<SetupEnv*>(ud);
            const ShaderSetupDescriptor* expected = get_shader_setup_descriptor(e->call_count);
            assert(expected != nullptr && expected->slot_index == slot_index);
            assert(expected->vertex_bytecode_va == vs_va && expected->pixel_bytecode_va == ps_va);
            const std::size_t idx = e->call_count++;
            if (idx == e->fail_at_call) {
                return false;
            }
            rec.vertex_shader = &e->dummy_com;
            rec.pixel_shader = &e->dummy_com;
            return true;
        };
        shooks.finalize_shaders = [](ShaderManager&, void* ud) {
            ++static_cast<SetupEnv*>(ud)->finalize_calls;
        };

        assert(setup_shaders(mgr, shooks));
        assert(senv.call_count == kShaderSetupCount);
        assert(senv.finalize_calls == 1u);
        assert(senv.com_releases == 0u);
        assert(mgr.shaders[202].vertex_shader == &senv.dummy_com);

        // Mid-sequence failure (call 10): must STILL execute all 225 calls, skip finalize,
        // and invoke linked release_shader_manager to release & null all created shader slots.
        mgr = ShaderManager{};
        senv.call_count = 0u;
        senv.fail_at_call = 10u;
        senv.finalize_calls = 0u;
        senv.com_releases = 0u;
        assert(!setup_shaders(mgr, shooks));
        assert(senv.call_count == kShaderSetupCount);
        assert(senv.finalize_calls == 0u);
        assert(senv.com_releases == 224u * 2u);
        assert(mgr.shaders[0].vertex_shader == nullptr && mgr.shaders[214].pixel_shader == nullptr);

        // Last-entry failure (call 224): also fails and releases without finalizing.
        mgr = ShaderManager{};
        senv.call_count = 0u;
        senv.fail_at_call = 224u;
        senv.finalize_calls = 0u;
        senv.com_releases = 0u;
        assert(!setup_shaders(mgr, shooks));
        assert(senv.call_count == kShaderSetupCount);
        assert(senv.finalize_calls == 0u);
        assert(senv.com_releases == 224u * 2u);
    }

    // 108. application_frame.S: run_application_frame (VA 0x4a0af0..0x4a1861)
    {
        struct FrameEnv {
            std::vector<std::string> log;
            void* waited_event = nullptr;
            std::uint32_t waited_timeout = 0u;
            void* signalled_event = nullptr;
            std::uint32_t fg_hwnd = 0u;
            std::vector<std::uint32_t> sleeps;
            std::int32_t coop_hr = 0;
            std::int32_t reset_hr = 0;
            bool restore_result = true;
            std::uint8_t request_ret = 1u;
            bool rt_override = false;
            std::vector<std::int64_t> qpc_seq;
            std::size_t qpc_cursor = 0u;
            std::int64_t qpf_value = 1000000;
            std::uint64_t gpu_t0 = 1000u;
            std::uint64_t gpu_t1 = 6000u;
            std::uint64_t gpu_freq = 1000000u;
            ComResource* backbuffer_ret = nullptr;
            DeviceViewport last_vp{};
            std::uint32_t clear_flags = 0u;
            std::vector<std::uint32_t> clear_colors;
            std::uint32_t present_count = 0u;
            FramePresentRect last_sec_rect{};
            std::uint32_t last_sec_hwnd = 0u;
            std::uint32_t post_calls = 0u;
            std::uint32_t last_post_arg_a = 0u;
            std::uint32_t last_post_arg_b = 0u;
            std::uint32_t stream_resets = 0u;
            std::uint32_t index_resets = 0u;
            ComResource* reset_vdecl_arg = nullptr;
            std::uint32_t viewport_size_calls = 0u;
            std::uint32_t flag_9a_calls = 0u;
            std::uint32_t flag_1a4_calls = 0u;
            Record28* append_rec28_dst = nullptr;
            Record44* append_rec44_dst = nullptr;
            FrameWorkBuffer* active_work = nullptr;
        };

        auto make_hooks = [](FrameEnv& env) -> ApplicationFrameHooks {
            ApplicationFrameHooks h{};
            h.user_data = &env;
            h.rodata.tick_scale_a0644c = 0.001f;
            h.rodata.min_interval_scale_a06564 = 0.5f;
            h.rodata.qpf_divisor_a06700 = 1000.0;
            h.wait_for_single_object = [](void* ev, std::uint32_t to, void* ud) {
                auto* e = static_cast<FrameEnv*>(ud);
                e->waited_event = ev;
                e->waited_timeout = to;
                e->log.emplace_back("wait");
            };
            h.set_event = [](void* ev, void* ud) {
                auto* e = static_cast<FrameEnv*>(ud);
                e->signalled_event = ev;
                e->log.emplace_back("set_event");
            };
            h.get_foreground_window = [](void* ud) -> std::uint32_t {
                return static_cast<FrameEnv*>(ud)->fg_hwnd;
            };
            h.sleep_ms = [](std::uint32_t ms, void* ud) {
                auto* e = static_cast<FrameEnv*>(ud);
                e->sleeps.push_back(ms);
                e->log.emplace_back("sleep");
            };
            h.query_performance_counter = [](std::int64_t* out, void* ud) {
                auto* e = static_cast<FrameEnv*>(ud);
                if (e->qpc_cursor < e->qpc_seq.size()) {
                    *out = e->qpc_seq[e->qpc_cursor++];
                } else if (!e->qpc_seq.empty()) {
                    *out = e->qpc_seq.back();
                } else {
                    *out = 0;
                }
            };
            h.query_performance_frequency = [](std::int64_t* out, void* ud) {
                *out = static_cast<FrameEnv*>(ud)->qpf_value;
            };
            h.dispatch_request_4a1900 = [](ApplicationFrameState&, void*, void* ud) -> std::uint8_t {
                auto* e = static_cast<FrameEnv*>(ud);
                e->log.emplace_back("dispatch_request");
                return e->request_ret;
            };
            h.set_viewport_size_4a22e0 = [](ApplicationFrameState&,
                                            std::uint32_t,
                                            std::uint32_t,
                                            void* ud) {
                ++static_cast<FrameEnv*>(ud)->viewport_size_calls;
            };
            h.device_test_cooperative_level = [](GraphicsDevice*, void* ud) -> std::int32_t {
                return static_cast<FrameEnv*>(ud)->coop_hr;
            };
            h.release_device_4a6330 = [](ApplicationFrameState& st, void* ud) {
                auto* e = static_cast<FrameEnv*>(ud);
                st.device_lost_a74 = 1u;
                e->log.emplace_back("release_device");
            };
            h.device_reset = [](GraphicsDevice*, PresentParameters56*, void* ud) -> std::int32_t {
                auto* e = static_cast<FrameEnv*>(ud);
                e->log.emplace_back("device_reset");
                return e->reset_hr;
            };
            h.restore_device_4a6560 = [](ApplicationFrameState&, void* ud) -> bool {
                auto* e = static_cast<FrameEnv*>(ud);
                e->log.emplace_back("restore_device");
                return e->restore_result;
            };
            h.flush_textures_override = [](TextureResourceManagerState&, void* ud) {
                static_cast<FrameEnv*>(ud)->log.emplace_back("flush_textures");
            };
            h.on_flag_9a_4adf00 = [](ApplicationFrameState&, std::uint32_t, std::uint32_t, void* ud) {
                ++static_cast<FrameEnv*>(ud)->flag_9a_calls;
            };
            h.on_flag_1a4_4b0840 = [](ApplicationFrameState&, void* ud) {
                ++static_cast<FrameEnv*>(ud)->flag_1a4_calls;
            };
            h.device_get_render_target = [](GraphicsDevice*,
                                            std::uint32_t,
                                            ComResource** out,
                                            void* ud) -> std::int32_t {
                *out = static_cast<FrameEnv*>(ud)->backbuffer_ret;
                return 0;
            };
            h.prepare_render_target_4a4f30 = [](ApplicationFrameState&, void* ud) -> bool {
                return static_cast<FrameEnv*>(ud)->rt_override;
            };
            h.device_clear = [](GraphicsDevice*,
                                std::uint32_t,
                                const void*,
                                std::uint32_t flags,
                                std::uint32_t color,
                                float,
                                std::uint32_t,
                                void* ud) -> std::int32_t {
                auto* e = static_cast<FrameEnv*>(ud);
                e->clear_flags = flags;
                e->clear_colors.push_back(color);
                return 0;
            };
            h.device_begin_scene = [](GraphicsDevice*, void* ud) -> std::int32_t {
                static_cast<FrameEnv*>(ud)->log.emplace_back("begin_scene");
                return 0;
            };
            h.render_pass_stage1_4a7a50 = [](ApplicationFrameState&,
                                             std::uint32_t pass,
                                             void* ud) {
                auto* e = static_cast<FrameEnv*>(ud);
                if (pass == 0u && e->active_work != nullptr &&
                    e->append_rec28_dst != nullptr && e->append_rec44_dst != nullptr) {
                    // Simulate pass 0 appending transient Record28 & Record44 items
                    // that pass 1 must truncate back to the pass-0 entry counts.
                    e->active_work->records28_24.end = e->append_rec28_dst;
                    e->active_work->records44_30.end = e->append_rec44_dst;
                }
            };
            h.device_set_viewport = [](GraphicsDevice*,
                                       const DeviceViewport* vp,
                                       void* ud) -> std::int32_t {
                static_cast<FrameEnv*>(ud)->last_vp = *vp;
                return 0;
            };
            h.prepare_post_4b53c0 = [](void*) -> std::uint32_t { return 0x1234u; };
            h.render_post_4abe30 = [](ApplicationFrameState&,
                                      std::uint32_t,
                                      std::uint32_t,
                                      std::uint32_t arg_a,
                                      std::uint32_t arg_b,
                                      void* ud) {
                auto* e = static_cast<FrameEnv*>(ud);
                ++e->post_calls;
                e->last_post_arg_a = arg_a;
                e->last_post_arg_b = arg_b;
            };
            h.device_end_scene = [](GraphicsDevice*, void* ud) -> std::int32_t {
                static_cast<FrameEnv*>(ud)->log.emplace_back("end_scene");
                return 0;
            };
            h.device_set_stream_source = [](GraphicsDevice*,
                                            std::uint32_t,
                                            ComResource*,
                                            std::uint32_t,
                                            std::uint32_t,
                                            void* ud) -> std::int32_t {
                ++static_cast<FrameEnv*>(ud)->stream_resets;
                return 0;
            };
            h.device_set_indices = [](GraphicsDevice*, ComResource*, void* ud) -> std::int32_t {
                ++static_cast<FrameEnv*>(ud)->index_resets;
                return 0;
            };
            h.device_set_vertex_declaration = [](GraphicsDevice*,
                                                 ComResource* decl,
                                                 void* ud) -> std::int32_t {
                static_cast<FrameEnv*>(ud)->reset_vdecl_arg = decl;
                return 0;
            };
            h.device_present = [](GraphicsDevice*,
                                  const FramePresentRect* src,
                                  const FramePresentRect*,
                                  std::uint32_t hwnd,
                                  const void*,
                                  void* ud) -> std::int32_t {
                auto* e = static_cast<FrameEnv*>(ud);
                ++e->present_count;
                if (src != nullptr) {
                    e->last_sec_rect = *src;
                    e->last_sec_hwnd = hwnd;
                }
                return 0;
            };
            h.query_issue = [](ComResource*, std::uint32_t flags, void* ud) -> std::int32_t {
                assert(flags == 1u);
                static_cast<FrameEnv*>(ud)->log.emplace_back("query_issue");
                return 0;
            };
            h.query_get_data = [](ComResource* q,
                                  std::uint64_t* out,
                                  std::uint32_t size,
                                  std::uint32_t flags,
                                  void* ud) -> std::int32_t {
                assert(size == 8u && flags == 0u);
                auto* e = static_cast<FrameEnv*>(ud);
                const auto tag = reinterpret_cast<std::uintptr_t>(q->user_data);
                if (tag == 1u) {
                    *out = e->gpu_t0;
                } else if (tag == 2u) {
                    *out = e->gpu_t1;
                } else {
                    *out = e->gpu_freq;
                }
                return 0;
            };
            return h;
        };

        int ev_start0 = 0, ev_done0 = 0, ev_start1 = 0, ev_done1 = 0;

        // 108a: Shutdown guard exits immediately without touching events.
        {
            FrameEnv env{};
            ApplicationFrameState st{};
            st.shutting_down_ba0 = 1u;
            run_application_frame(st, make_hooks(env));
            assert(env.log.empty());
        }

        // 108b: Pending request path dispatches 0x4a1900, clears request, signals event,
        // and does NOT mark frame_done or flip active_buffer_index_488.
        {
            FrameEnv env{};
            env.request_ret = 1u;
            ApplicationFrameState st{};
            int req_token = 0;
            st.active_buffer_index_488 = 0u;
            st.frame_start_events_458[0] = &ev_start0;
            st.frame_done_events_460[0] = &ev_done0;
            st.pending_request_ba4 = &req_token;
            run_application_frame(st, make_hooks(env));
            assert(env.waited_event == &ev_start0 && env.waited_timeout == kFrameWaitInfinite);
            assert(env.signalled_event == &ev_done0);
            assert(st.request_result_ba8 == 1u && st.pending_request_ba4 == nullptr);
            assert(st.frame_done_454[0] == 0u && st.active_buffer_index_488 == 0u);
        }

        // 108c: Skip-render flag bypasses rendering, marks done, flips buffer index, signals event.
        {
            FrameEnv env{};
            FrameWorkBuffer wb{};
            wb.skip_render_91 = 1u;
            ApplicationFrameState st{};
            st.active_buffer_index_488 = 1u;
            st.frame_start_events_458[1] = &ev_start1;
            st.frame_done_events_460[1] = &ev_done1;
            st.work_buffers_468[1] = &wb;
            run_application_frame(st, make_hooks(env));
            assert(st.frame_done_454[1] == 1u && st.active_buffer_index_488 == 0u);
            assert(env.signalled_event == &ev_done1 && env.present_count == 0u);
        }

        // 108d: D3DERR_DEVICELOST releases device once and sleeps 50ms.
        {
            FrameEnv env{};
            env.coop_hr = kD3dErrDeviceLost;
            FrameWorkBuffer wb{};
            ApplicationFrameState st{};
            st.frame_start_events_458[0] = &ev_start0;
            st.frame_done_events_460[0] = &ev_done0;
            st.work_buffers_468[0] = &wb;
            run_application_frame(st, make_hooks(env));
            assert(st.device_lost_a74 == 1u);
            assert(env.sleeps.size() == 1u && env.sleeps[0] == kFrameDeviceLostSleepMs);
            assert(st.frame_done_454[0] == 1u && st.active_buffer_index_488 == 1u);
        }

        // 108e: D3DERR_DEVICENOTRESET -> release + Reset(0) + restore(false ignored!) -> still renders!
        {
            FrameEnv env{};
            env.coop_hr = kD3dErrDeviceNotReset;
            env.reset_hr = 0;
            env.restore_result = false; // Deliberately ignored by original application_frame.S!
            // QPC sequence: pass0(a,b,mid), pacing(now -> 16ms elapsed, already == target 16ms)
            env.qpc_seq = {1000, 1000, 3000, 16000};
            FrameWorkBuffer wb{};
            ApplicationFrameState st{};
            st.frame_interval_ms_4b4 = 16.0f;
            st.qpc_ticks_per_unit_c00b50 = 1.0; // 1 tick = 1 us
            st.last_frame_qpc_lo_4c0 = 0u;
            st.frame_start_events_458[0] = &ev_start0;
            st.frame_done_events_460[0] = &ev_done0;
            st.work_buffers_468[0] = &wb;
            run_application_frame(st, make_hooks(env));
            assert(env.present_count == 1u);
            assert(st.cpu_pass_ms_b98 == 2.0f);
            assert(st.frame_steps_4d0[0] == 1u && st.last_frame_steps_4d8 == 1u);
        }

        // 108f: Full 2-pass frame with view records (mode 0 & mode 3), perf rollover,
        // Record28/Record44 pass-1 truncation, GPU query readout, spin/sleep pacing,
        // phase-drift fmod adjustment, and 1s FPS rollover.
        {
            FrameEnv env{};
            WindowState win{};
            win.primary_window = 0x101u;
            win.secondary_window = 0x202u;

            // Manager mode-3 scale table: 4 x 16-byte slots (64 bytes); target_id=2 -> slot 1,
            // read float at offset 1*16 + 0x1c = 0x2c = 2.5f.
            std::uint8_t slot_buf[64]{};
            const float mode3_scale = 2.5f;
            std::memcpy(slot_buf + 0x2cu, &mode3_scale, sizeof(float));
            GraphicsManagerState gman{};
            gman.records_1c0.begin = slot_buf;
            gman.records_1c0.end = slot_buf + sizeof(slot_buf);
            gman.sentinel_1cc[2] = 1u;

            FrameViewRecord rec0{};
            rec0.mode_5dc = 0u;
            rec0.x_78 = 10.0f;
            rec0.y_7c = 20.0f;
            rec0.right_80 = 110.0f;
            rec0.bottom_84 = 220.0f;
            rec0.clip_5bc[0] = 1.0f;
            rec0.clip_5bc[1] = 2.0f;
            rec0.clip_5bc[2] = 3.0f;
            rec0.clip_5bc[3] = 4.0f;

            FrameViewRecord rec3{};
            rec3.mode_5dc = 3u;
            rec3.target_id_5d4 = 2;
            rec3.x_78 = 4.0f;
            rec3.y_7c = 6.0f;
            rec3.width_88 = 20.0f;
            rec3.height_8c = 10.0f;
            rec3.clip_5bc[0] = 2.0f;
            rec3.clip_5bc[1] = 4.0f;
            rec3.clip_5bc[2] = 6.0f;
            rec3.clip_5bc[3] = 8.0f;

            FrameViewRecord* view_ptrs[2] = {&rec0, &rec3};
            Record28 r28_storage[3]{};
            Record44 r44_storage[3]{};

            FrameWorkBuffer wb{};
            wb.view_records_begin_00 = view_ptrs;
            wb.view_records_end_04 = view_ptrs + 2;
            wb.records28_24.begin = r28_storage;
            wb.records28_24.end = r28_storage + 1;
            wb.records28_24.capacity_end = r28_storage + 3;
            wb.records44_30.begin = r44_storage;
            wb.records44_30.end = r44_storage + 1;
            wb.records44_30.capacity_end = r44_storage + 3;
            wb.clear_colors_74[0] = 0xff112233u;
            wb.clear_colors_74[1] = 0xff445566u;
            wb.frame_ticks_80 = 2u;
            wb.post_flags_84 = 0x10u;
            wb.viewport_mode_92 = 1u;
            wb.flag_93 = 7u;
            wb.flag_98 = 1u;
            wb.flag_99 = 3u;
            wb.flag_9a = 1u;
            wb.flag_1a4 = 1u;

            env.active_work = &wb;
            env.append_rec28_dst = r28_storage + 3;
            env.append_rec44_dst = r44_storage + 3;

            ComResource q_cur0{nullptr, reinterpret_cast<void*>(1u)};
            ComResource q_cur1{nullptr, reinterpret_cast<void*>(2u)};
            ComResource q_cur2{nullptr, reinterpret_cast<void*>(3u)};
            ComResource q_prev0{nullptr, reinterpret_cast<void*>(1u)};
            ComResource q_prev1{nullptr, reinterpret_cast<void*>(2u)};
            ComResource q_prev2{nullptr, reinterpret_cast<void*>(3u)};
            ComResource default_vd{};
            ComResource backbuf{};
            env.backbuffer_ret = &backbuf;

            // QPC sequence (1 tick = 1 us):
            // pass 0: a=0, start=1000, mid=4000 (3ms)
            // pass 1: a=4000, start=5000, mid=7000 (2ms)
            // pacing: initial now=20000 (20ms, target=ceil(20/16)*16=32ms; remaining 12ms > 2ms -> Sleep(1)),
            //         spin1 now=31000 (31ms; remaining 1ms <= 2ms -> no sleep),
            //         spin2 now=34000 (34ms >= 32ms -> exit; fmod(34, 16) = 2ms -> adjust last_qpc by -2000 -> 32000).
            env.qpc_seq = {0, 1000, 4000, 4000, 5000, 7000, 20000, 31000, 34000};

            ApplicationFrameState st{};
            st.window_bfcc28 = &win;
            st.manager_bfcd0c = &gman;
            st.global_bfcc08 = 0x5678u;
            st.qpc_ticks_per_unit_c00b50 = 1.0;
            st.active_buffer_index_488 = 0u;
            st.frame_counter_4c4 = 1u; // increments to 2 -> enables GPU query readout on prev_idx (1)
            st.frame_start_events_458[0] = &ev_start0;
            st.frame_done_events_460[0] = &ev_done0;
            st.work_buffers_468[0] = &wb;
            st.queries_470[0][0] = &q_cur0;
            st.queries_470[0][1] = &q_cur1;
            st.queries_470[0][2] = &q_cur2;
            st.queries_470[1][0] = &q_prev0;
            st.queries_470[1][1] = &q_prev1;
            st.queries_470[1][2] = &q_prev2;
            st.requested_width_48c = 1280u;
            st.requested_height_490 = 720u;
            st.viewport_width_494 = 1280u;
            st.viewport_height_498 = 720u;
            st.viewport_x_49c = 5;
            st.viewport_y_4a0 = 7;
            st.use_custom_viewport_01 = 1u;
            st.custom_viewport_1c = DeviceViewport{1u, 2u, 320u, 240u, 0.0f, 1.0f};
            st.has_stencil_208 = 1u;
            st.secondary_width_254 = 640u;
            st.secondary_height_258 = 360u;
            st.default_vdecl_298 = &default_vd;
            st.frame_interval_ms_4b4 = 16.0f;
            st.last_frame_ms_b90 = 25.0f;
            st.perf_window_ms_b7c = 10.0f; // 10 - 25 = -15 <= 0 -> rollover!
            st.perf_counters_ab0[0].peak_0c = 99u;
            st.perf_counters_ab0[0].current_04 = 42u;
            st.perf_counters_ab0[0].field_00 = 7u;
            st.cached_stream_vb_a68 = 1u;
            st.cached_indices_a70 = 1u;
            st.cached_vdecl_a64 = 1u;
            st.field_a9c = 9u;
            st.field_aa0 = 8u;
            st.field_aa4 = 77u;
            st.fps_accum_ms_b84 = 980.0f; // + 34 = 1014 >= 1000 -> rollover!
            st.fps_frame_count_b88 = 59u;

            run_application_frame(st, make_hooks(env));

            assert(env.viewport_size_calls == 1u && st.viewport_mode_4b8 == 1u && st.flag_4b9 == 7u);
            assert(st.perf_counters_ab0[0].latched_peak_08 == 99u);
            assert(st.perf_counters_ab0[0].peak_0c == 42u);
            assert(st.perf_counters_ab0[0].field_00 == 0u && st.perf_counters_ab0[0].current_04 == 0u);
            assert(st.perf_window_ms_b7c == kFramePerfWindowResetMs);
            assert(rec0.x_78 == 15.0f && rec0.y_7c == 27.0f && rec0.right_80 == 115.0f &&
                   rec0.bottom_84 == 227.0f && rec0.clip_5bc[0] == 6.0f && rec0.clip_5bc[3] == 11.0f);
            assert(rec3.x_78 == 10.0f && rec3.y_7c == 15.0f && rec3.width_88 == 50.0f &&
                   rec3.height_8c == 25.0f && rec3.right_80 == 59.0f && rec3.bottom_84 == 39.0f &&
                   rec3.clip_5bc[0] == 5.0f && rec3.clip_5bc[3] == 20.0f);
            assert(st.frame_ticks_4c8 == 2u);
            assert(st.elapsed_time_4cc > 0.0319f && st.elapsed_time_4cc < 0.0321f);
            assert(st.flag_00 == 1u && st.flag_02 == 3u);
            assert(env.flag_9a_calls == 1u && env.flag_1a4_calls == 1u);
            // Pass 1 truncated Record28 and Record44 back to 1 element each.
            assert(wb.records28_24.end == r28_storage + 1);
            assert(wb.records44_30.end == r44_storage + 1);
            assert(env.clear_flags == kFrameClearTargetZStencil);
            assert(env.clear_colors.size() == 2u && env.clear_colors[0] == 0xff112233u &&
                   env.clear_colors[1] == 0xff445566u);
            assert(env.last_vp.width == 320u && env.last_vp.height == 240u);
            assert(env.post_calls == 2u && env.last_post_arg_a == 0x1234u &&
                   env.last_post_arg_b == 0x5678u);
            assert(env.stream_resets == 1u && env.index_resets == 1u &&
                   env.reset_vdecl_arg == &default_vd);
            assert(env.present_count == 2u);
            assert(env.last_sec_rect.left == 0 && env.last_sec_rect.top == 0 &&
                   env.last_sec_rect.right == 640 && env.last_sec_rect.bottom == 360 &&
                   env.last_sec_hwnd == 0x202u);
            assert(st.field_a9c == 0u && st.field_aa0 == 0u && st.field_aa8 == 77u);
            assert(st.gpu_frame_ms_b94 == 5.0f); // (6000 - 1000) / 1000000 * 1000
            assert(env.sleeps.size() == 1u && env.sleeps[0] == 1u);
            assert(st.frame_steps_4d0[0] == 2u && st.last_frame_steps_4d8 == 2u);
            assert(st.last_frame_ms_b90 == 34.0f);
            assert(st.last_frame_qpc_lo_4c0 == 32000u); // 34000 - (1000000/1000 * fmod(34, 16)=2)
            assert(st.fps_accum_ms_b84 == 0.0f && st.fps_frame_count_b88 == 0u);
            assert(st.fps_b8c > 59.17f && st.fps_b8c < 59.18f);
            assert(st.frame_done_454[0] == 1u && st.active_buffer_index_488 == 1u);
        }
    }

    // 109. shader_common_parameters.S: bind_shader_common_parameters (VA 0x542230..0x542335)
    {
        struct CommonParamLog {
            ConstantTable* vertex_a = nullptr;
            ConstantTable* vertex_b = nullptr;
            ConstantTable* pixel_a = nullptr;
            ConstantTable* pixel_b = nullptr;
            ConstantTable** vertex_slot = nullptr;
            ConstantTable** pixel_slot = nullptr;
            ParameterHandle* handles = nullptr;
            std::vector<std::string> names;
            std::vector<ConstantTable*> tables;
        };

        ConstantTable vt_a{};
        ConstantTable vt_b{};
        ConstantTable pt_a{};
        ConstantTable pt_b{};
        ConstantTable* cur_v = &vt_a;
        ConstantTable* cur_p = &pt_a;
        ParameterHandle handles[kShaderCommonParameterCount]{};
        for (ParameterHandle& h : handles) {
            h = "sentinel";
        }

        CommonParamLog log{};
        log.vertex_a = &vt_a;
        log.vertex_b = &vt_b;
        log.pixel_a = &pt_a;
        log.pixel_b = &pt_b;
        log.vertex_slot = &cur_v;
        log.pixel_slot = &cur_p;
        log.handles = handles;

        ShaderCommonParameterHooks chooks{};
        chooks.user_data = &log;
        chooks.lookup_parameter = [](ConstantTable* table,
                                     const char* name,
                                     void* ud) -> ParameterHandle {
            auto* l = static_cast<CommonParamLog*>(ud);
            const std::size_t step = l->names.size();
            l->names.emplace_back(name);
            l->tables.push_back(table);
            // Verify previous store is already visible before this call runs.
            if (step == 6u) {
                // Step 5 ("alphaValue") wrote common_handles[6], leaving [5] untouched.
                assert(std::strcmp(l->handles[6], "alphaValue") == 0);
                assert(std::strcmp(l->handles[5], "sentinel") == 0);
                // Mutate both constant-table pointers mid-sequence to verify fresh reloads.
                *l->vertex_slot = l->vertex_b;
                *l->pixel_slot = l->pixel_b;
            }
            if (step == 12u) {
                // Step 11 ("shadowMapPos") wrote common_handles[5].
                assert(std::strcmp(l->handles[5], "shadowMapPos") == 0);
            }
            // Return nullptr on step 3 ("gFogColour") to confirm no early exit and null store.
            if (step == 3u) {
                return nullptr;
            }
            return name;
        };

        bind_shader_common_parameters(cur_v, cur_p, handles, chooks);

        assert(log.names.size() == kShaderCommonParameterCount);
        const char* const kExpectedOrder[kShaderCommonParameterCount] = {
            "g_repositionParams", "g_repositionParams", "gFogParams",     "gFogColour",
            "gFogHeightParams",   "alphaValue",         "g_specularScale","g_specularPower",
            "g_ambientColor",     "g_diffuseColor",     "g_specularColor","shadowMapPos",
            "maskColor",          "shadowColor",        "skinMatrixArray","g_morphAmounts",
        };
        const bool kExpectedIsPixel[kShaderCommonParameterCount] = {
            false, true, true, true, true, true, true, true,
            true,  true, true, false, true, true, false, false,
        };
        for (std::size_t i = 0u; i != kShaderCommonParameterCount; ++i) {
            assert(log.names[i] == kExpectedOrder[i]);
            ConstantTable* const expected_tbl =
                kExpectedIsPixel[i] ? ((i <= 6u) ? &pt_a : &pt_b)
                                    : ((i <= 6u) ? &vt_a : &vt_b);
            assert(log.tables[i] == expected_tbl);
        }
        assert(std::strcmp(handles[0], "g_repositionParams") == 0);
        assert(std::strcmp(handles[1], "g_repositionParams") == 0);
        assert(std::strcmp(handles[2], "gFogParams") == 0);
        assert(handles[3] == nullptr);
        assert(std::strcmp(handles[4], "gFogHeightParams") == 0);
        assert(std::strcmp(handles[5], "shadowMapPos") == 0);
        assert(std::strcmp(handles[6], "alphaValue") == 0);
        assert(std::strcmp(handles[7], "g_specularScale") == 0);
        assert(std::strcmp(handles[8], "g_specularPower") == 0);
        assert(std::strcmp(handles[9], "g_ambientColor") == 0);
        assert(std::strcmp(handles[10], "g_diffuseColor") == 0);
        assert(std::strcmp(handles[11], "g_specularColor") == 0);
        assert(std::strcmp(handles[12], "maskColor") == 0);
        assert(std::strcmp(handles[13], "shadowColor") == 0);
        assert(std::strcmp(handles[14], "skinMatrixArray") == 0);
        assert(std::strcmp(handles[15], "g_morphAmounts") == 0);

        // Default fallback (hooks.lookup_parameter == nullptr) calls lookup_shader_parameter.
        struct SimpleTableData {
            std::vector<const char*> names;
        };
        ConstantTableVtable simple_vt{};
        simple_vt.get_description = [](ConstantTable* t, ConstantTableDescription* out) -> std::int32_t {
            auto* d = static_cast<SimpleTableData*>(t->user_data);
            out->constants = static_cast<std::uint32_t>(d->names.size());
            return 0;
        };
        simple_vt.get_constant = [](ConstantTable* t, ParameterHandle, std::uint32_t idx) -> ParameterHandle {
            auto* d = static_cast<SimpleTableData*>(t->user_data);
            return (idx < d->names.size()) ? d->names[idx] : nullptr;
        };
        simple_vt.get_parameter_description = [](ConstantTable*,
                                                 ParameterHandle h,
                                                 ParameterDescription* out,
                                                 std::uint32_t*) -> std::int32_t {
            out->name = h;
            return 0;
        };
        SimpleTableData vdata{{"shadowMapPos", "skinMatrixArray", "g_morphAmounts"}};
        SimpleTableData pdata{{"gFogParams", "alphaValue", "maskColor"}};
        ConstantTable vtbl_real{&simple_vt, &vdata};
        ConstantTable ptbl_real{&simple_vt, &pdata};
        ConstantTable* rv = &vtbl_real;
        ConstantTable* rp = &ptbl_real;
        ParameterHandle real_handles[kShaderCommonParameterCount]{};
        bind_shader_common_parameters(rv, rp, real_handles);
        assert(real_handles[0] == nullptr);
        assert(real_handles[2] != nullptr && std::strcmp(real_handles[2], "gFogParams") == 0);
        assert(real_handles[5] != nullptr && std::strcmp(real_handles[5], "shadowMapPos") == 0);
        assert(real_handles[6] != nullptr && std::strcmp(real_handles[6], "alphaValue") == 0);
        assert(real_handles[12] != nullptr && std::strcmp(real_handles[12], "maskColor") == 0);
        assert(real_handles[14] != nullptr && std::strcmp(real_handles[14], "skinMatrixArray") == 0);
        assert(real_handles[15] != nullptr && std::strcmp(real_handles[15], "g_morphAmounts") == 0);
    }

    // 110. Inline wsShaderRearView (0xa024b4) & wsShaderCarLivery (0xa0199c) from shader_finalize.S
    {
        // RearViewShader: slot9 direct get_constant_by_name("gMtxWorldViewProj"), no init_common.
        struct Slot9Log {
            std::vector<std::string> names;
            std::uint32_t common_calls = 0;
        } s9log{};
        ConstantTableVtable s9_vt{};
        s9_vt.get_constant_by_name = [](ConstantTable* t,
                                        ParameterHandle parent,
                                        const char* name) -> ParameterHandle {
            assert(parent == nullptr);
            auto* l = static_cast<Slot9Log*>(t->user_data);
            l->names.emplace_back(name);
            return name;
        };
        ConstantTable rv_vt{&s9_vt, &s9log};
        ConstantTable rv_pt{&s9_vt, &s9log};

        ShaderProgramEntry prog109{};
        prog109.vertex_shader = 0x10901u;
        prog109.vertex_constants = &rv_vt;
        prog109.pixel_shader = 0x10902u;
        prog109.pixel_constants = &rv_pt;

        ShaderCtorHooks rv_hooks{};
        rv_hooks.user_data = &prog109;
        rv_hooks.resolve_program = [](std::uint32_t idx, void* ud) -> ShaderProgramEntry {
            assert(idx == 109u);
            return *static_cast<ShaderProgramEntry*>(ud);
        };
        rv_hooks.init_common = [](ShaderBase&, ConstantTable*, ConstantTable*, ParameterHandle*,
                                  void*, void*) {
            assert(false && "RearViewShader must not invoke init_common");
        };

        RearViewShader rv{};
        init_rear_view_shader(rv, 109u, rv_hooks);
        assert(rv.base.vtable == kWsShaderRearViewVtable);
        assert(rv.vertex_shader == 0x10901u && rv.base.unknown_04 == 0x10901u);
        assert(rv.pixel_shader == 0x10902u && rv.base.unknown_08 == 0x10902u);
        assert(rv.vertex_constants == &rv_vt);
        assert(rv.world_view_projection != nullptr &&
               std::strcmp(rv.world_view_projection, "gMtxWorldViewProj") == 0);
        assert(s9log.names.size() == 1u && s9log.names[0] == "gMtxWorldViewProj");

        // CarLiveryShader: 34 ordered lookups + linked bind_shader_common_parameters (16 lookups).
        struct LiveryLog {
            ConstantTable* vt = nullptr;
            ConstantTable* pt = nullptr;
            std::vector<std::string> names;
            std::vector<ConstantTable*> tables;
        } llog{};
        ConstantTable lv_vt{};
        ConstantTable lv_pt{};
        llog.vt = &lv_vt;
        llog.pt = &lv_pt;

        ShaderCtorHooks lv_hooks{};
        lv_hooks.user_data = &llog;
        lv_hooks.resolve_program = [](std::uint32_t idx, void* ud) -> ShaderProgramEntry {
            assert(idx == 131u);
            auto* l = static_cast<LiveryLog*>(ud);
            return ShaderProgramEntry{0x8301u, l->vt, 0x8302u, l->pt};
        };
        lv_hooks.lookup_parameter = [](ConstantTable* tbl,
                                       const char* name,
                                       void* ud) -> ParameterHandle {
            auto* l = static_cast<LiveryLog*>(ud);
            l->names.emplace_back(name);
            l->tables.push_back(tbl);
            return name;
        };

        CarLiveryShader livery{};
        livery.field_5c = 0xdeadbeefu;
        livery.tail_1c8[2] = 0x1234u;
        livery.flag_1e4 = 1u;
        livery.field_1e8 = 99u;
        init_car_livery_shader(livery, 131u, 1u, 2u, lv_hooks);

        assert(livery.base.vtable == kWsShaderCarLiveryVtable);
        assert(livery.field_0c == 1u && livery.base.fields_0c_through_38[0] == 1u);
        assert(livery.variant_58 == 2u && livery.field_5c == 0u);
        assert(livery.tail_1c8[0] == 0u && livery.tail_1c8[1] == 0u &&
               livery.tail_1c8[2] == 0u && livery.tail_1c8[3] == 0u);
        assert(livery.tail_1d8 == 1.0f && livery.tail_1dc == 0u && livery.tail_1e0 == 0u);
        assert(livery.flag_1e4 == 0u && livery.field_1e8 == 0u);
        for (std::size_t i = 0u; i != 16u; ++i) {
            assert(livery.transform[i] == ((i % 5u == 0u) ? 1.0f : 0.0f));
        }
        // 34 livery lookups + 16 common-parameter lookups = 50 total lookups.
        assert(llog.names.size() == 50u);
        assert(llog.names[0] == "matWorldViewProj" && llog.tables[0] == &lv_vt);
        assert(llog.names[5] == "carWorld" && llog.tables[5] == &lv_vt);
        assert(llog.names[11] == "lightAmbient" && llog.tables[11] == &lv_pt);
        assert(llog.names[14] == "mudScratchChromeBlend" && llog.tables[14] == &lv_pt);
        assert(llog.names[20] == "g_mudArray" && llog.tables[20] == &lv_vt);
        assert(llog.names[30] == "g_dirtColor" && llog.tables[30] == &lv_pt);
        assert(llog.names[33] == "g_envMapScroll" && llog.tables[33] == &lv_pt);
        assert(llog.names[34] == "g_repositionParams" && llog.tables[34] == &lv_vt);
        assert(llog.names[49] == "g_morphAmounts" && llog.tables[49] == &lv_vt);
        assert(std::strcmp(livery.world_view_projection, "matWorldViewProj") == 0);
        assert(std::strcmp(livery.car_world, "carWorld") == 0);
        assert(std::strcmp(livery.mud_scratch_chrome_blend, "mudScratchChromeBlend") == 0);
        assert(std::strcmp(livery.dirt_color, "g_dirtColor") == 0);
        assert(std::strcmp(livery.env_map_scroll, "g_envMapScroll") == 0);
        assert(std::strcmp(livery.common_handles[5], "shadowMapPos") == 0);
        assert(std::strcmp(livery.common_handles[6], "alphaValue") == 0);
        assert(std::strcmp(livery.common_handles[15], "g_morphAmounts") == 0);
    }

    // 111. shader_finalize.S: descriptors, overrides, finalize_shaders & setup_shaders link (VA 0x530200..0x535631)
    {
        assert(get_shader_finalize_descriptor(kShaderFinalizeCount) == nullptr);
        assert(get_shader_finalize_override(kShaderFinalizeOverrideCount) == nullptr);

        // Validate table invariants across all 256 descriptors and 54 overrides.
        std::size_t count_direct = 0u;
        std::size_t count_rear_view = 0u;
        std::size_t count_car_livery = 0u;
        std::size_t count_prev_ecx = 0u;
        std::size_t count_xmm = 0u;
        for (std::size_t i = 0u; i != kShaderFinalizeCount; ++i) {
            const ShaderFinalizeDescriptor* d = get_shader_finalize_descriptor(i);
            assert(d != nullptr);
            assert(d->alloc_size > 0u);
            assert(d->slot_index >= 1u && d->slot_index < ShaderBindings::kColumnCount);
            if (d->kind == ShaderFinalizeEntryKind::kDirectCtor) {
                ++count_direct;
                assert(d->ctor_va != 0u);
            } else if (d->kind == ShaderFinalizeEntryKind::kInlineRearView) {
                ++count_rear_view;
                assert(d->alloc_size == 0x5cu && d->ctor_va == 0u);
            } else {
                ++count_car_livery;
                assert(d->alloc_size == 0x1ecu && d->ctor_va == 0u);
            }
            if (d->prev_shader_arg_index != 0xffu) {
                ++count_prev_ecx;
            }
            if (d->xmm_rodata_va != 0u) {
                ++count_xmm;
            }
        }
        assert(count_direct == 249u && count_rear_view == 2u && count_car_livery == 5u);
        assert(count_prev_ecx == 20u && count_xmm == 6u);

        // Spot-check key descriptors from assembly.
        const ShaderFinalizeDescriptor* d0 = get_shader_finalize_descriptor(0u);
        assert(d0->ctor_va == 0x0052ca50u && d0->alloc_size == 0x15cu && d0->slot_index == 1u &&
               d0->arg_count == 1u && d0->args[0] == 0u);
        const ShaderFinalizeDescriptor* d50 = get_shader_finalize_descriptor(50u);
        assert(d50->kind == ShaderFinalizeEntryKind::kInlineRearView && d50->slot_index == 14u &&
               d50->args[0] == 109u);
        const ShaderFinalizeDescriptor* d56 = get_shader_finalize_descriptor(56u);
        assert(d56->ctor_va == 0x005794f0u && d56->alloc_size == 0x88u && d56->slot_index == 242u &&
               d56->arg_count == 0u);
        const ShaderFinalizeDescriptor* d80 = get_shader_finalize_descriptor(80u);
        assert(d80->ctor_va == 0x005788c0u && d80->alloc_size == 0x1a4u && d80->slot_index == 240u &&
               d80->prev_shader_arg_index == 0u);
        const ShaderFinalizeDescriptor* d167 = get_shader_finalize_descriptor(167u);
        assert(d167->ctor_va == 0x00580ad0u && d167->alloc_size == 0xb4u && d167->slot_index == 83u &&
               d167->args[0] == 0x6fu && d167->xmm_rodata_va == 0x00a07130u);
        const ShaderFinalizeDescriptor* d188 = get_shader_finalize_descriptor(188u);
        assert(d188->kind == ShaderFinalizeEntryKind::kInlineCarLivery && d188->slot_index == 104u &&
               d188->args[0] == 131u && d188->args[1] == 1u && d188->args[2] == 2u);
        const ShaderFinalizeDescriptor* d255 = get_shader_finalize_descriptor(255u);
        assert(d255->ctor_va == 0x0057cee0u && d255->alloc_size == 0xc4u && d255->slot_index == 207u &&
               d255->arg_count == 3u && d255->prev_shader_arg_index == 2u &&
               d255->args[0] == 0xa4u && d255->args[1] == 0x009ffdc8u);

        for (std::size_t i = 0u; i != kShaderFinalizeOverrideCount; ++i) {
            const ShaderFinalizeOverride* ov = get_shader_finalize_override(i);
            assert(ov != nullptr);
            assert(ov->dst_table == 2u || ov->dst_table == 4u || ov->dst_table == 5u);
            assert(ov->dst_column < ShaderBindings::kColumnCount);
            assert(ov->src_column < ShaderBindings::kColumnCount);
        }

        // Full finalize_shaders execution with null-allocation fault injection,
        // prev_shader verification, dedicated inline hooks, and tail checks.
        struct FinalizeTestEnv {
            ShaderBinding pool[kShaderFinalizeCount]{};
            std::size_t alloc_count = 0u;
            std::size_t ctor_count = 0u;
            std::size_t rear_view_count = 0u;
            std::size_t car_livery_count = 0u;
            ShaderBinding* observed_drift_prev = nullptr;
            ShaderBinding* observed_237_prev = nullptr;
            ShaderBinding* observed_238_prev = nullptr;
            bool fail_index_50 = true;   // fail RearView #50 (slot 14)
            bool fail_index_237 = true;  // fail 0x57cee0 #237 (slot 191) -> #238 must observe nullptr prev!
        } fenv{};

        ShaderManager mgr{};
        ShaderBinding sentinel_col0{};
        ShaderBinding sentinel_t1_11{};
        ShaderBinding sentinel_t3_200{};
        mgr.bindings.tables[0][0] = &sentinel_col0;
        mgr.bindings.tables[1][11] = &sentinel_t1_11;
        mgr.bindings.tables[3][200] = &sentinel_t3_200;

        ShaderBinding** active_slot_e18 = nullptr;
        ShaderFinalizeHooks fhooks{};
        fhooks.active_table_slot = &active_slot_e18;
        fhooks.user_data = &fenv;
        fhooks.allocate_shader = [](std::size_t size, void* ud) -> void* {
            auto* e = static_cast<FinalizeTestEnv*>(ud);
            const std::size_t idx = e->alloc_count++;
            assert(idx < kShaderFinalizeCount);
            assert(size == get_shader_finalize_descriptor(idx)->alloc_size);
            if ((idx == 50u && e->fail_index_50) || (idx == 237u && e->fail_index_237)) {
                return nullptr;
            }
            return &e->pool[idx];
        };
        fhooks.construct_shader = [](const ShaderFinalizeDescriptor& desc,
                                     void* storage,
                                     ShaderBinding* prev_shader,
                                     ShaderManager&,
                                     void* ud) -> ShaderBinding* {
            auto* e = static_cast<FinalizeTestEnv*>(ud);
            auto* obj = static_cast<ShaderBinding*>(storage);
            const std::size_t idx = static_cast<std::size_t>(obj - e->pool);
            ++e->ctor_count;
            if (idx == 80u) {
                assert(desc.ctor_va == 0x005788c0u);
                e->observed_drift_prev = prev_shader;
            } else if (idx == 237u) {
                assert(false && "Null allocation at #237 must skip constructor");
            } else if (idx == 238u) {
                assert(desc.ctor_va == 0x0057cee0u);
                e->observed_238_prev = prev_shader;
            } else if (idx == 239u) {
                assert(prev_shader == &e->pool[238]);
            }
            return obj;
        };
        fhooks.construct_inline_rear_view = [](const ShaderFinalizeDescriptor& desc,
                                               void* storage,
                                               ShaderManager&,
                                               void* ud) -> ShaderBinding* {
            auto* e = static_cast<FinalizeTestEnv*>(ud);
            assert(desc.kind == ShaderFinalizeEntryKind::kInlineRearView);
            assert(desc.slot_index == 15u); // #50 (slot 14) failed allocation
            ++e->rear_view_count;
            return static_cast<ShaderBinding*>(storage);
        };
        fhooks.construct_inline_car_livery = [](const ShaderFinalizeDescriptor& desc,
                                                void* storage,
                                                ShaderManager&,
                                                void* ud) -> ShaderBinding* {
            auto* e = static_cast<FinalizeTestEnv*>(ud);
            assert(desc.kind == ShaderFinalizeEntryKind::kInlineCarLivery);
            ++e->car_livery_count;
            return static_cast<ShaderBinding*>(storage);
        };

        finalize_shaders(mgr, fhooks);

        assert(active_slot_e18 == mgr.bindings.tables[0]);
        assert(fenv.alloc_count == kShaderFinalizeCount);
        // 249 direct - 1 failed (#237) = 248 direct ctors; 1 RearView (#51); 5 CarLivery (#188..#192).
        assert(fenv.ctor_count == 248u);
        assert(fenv.rear_view_count == 1u);
        assert(fenv.car_livery_count == 5u);
        // Null-allocation slots received nullptr; prev_ecx propagated accurately.
        assert(mgr.bindings.tables[0][14] == nullptr);
        assert(mgr.bindings.tables[0][15] == &fenv.pool[51]);
        assert(mgr.bindings.tables[0][191] == nullptr);
        assert(fenv.observed_drift_prev == &fenv.pool[79]);
        assert(fenv.observed_238_prev == nullptr);
        // Duplicate slot writes preserve the second allocation (#139 overwrote #16 at slot 243).
        assert(mgr.bindings.tables[0][243] == &fenv.pool[139]);
        assert(mgr.bindings.tables[0][274] == &fenv.pool[164]);

        // Prefix copy: tables[0][0..10] replicated into tables[1..5][0..10].
        for (std::size_t t = 1u; t != ShaderBindings::kTableCount; ++t) {
            assert(mgr.bindings.tables[t][0] == &sentinel_col0);
            for (std::size_t c = 1u; c != kShaderFinalizePrefixCopyCount; ++c) {
                assert(mgr.bindings.tables[t][c] == mgr.bindings.tables[0][c]);
            }
        }
        // Tables 1 and 3 beyond index 10 are untouched by finalize_shaders.
        assert(mgr.bindings.tables[1][11] == &sentinel_t1_11);
        assert(mgr.bindings.tables[3][200] == &sentinel_t3_200);

        // Non-overridden columns in tables 2, 4, 5 match their range-fill sources (24, 20, 31).
        assert(mgr.bindings.tables[2][11] == mgr.bindings.tables[0][24]);
        assert(mgr.bindings.tables[2][279] == mgr.bindings.tables[0][24]);
        assert(mgr.bindings.tables[4][11] == mgr.bindings.tables[0][20]);
        assert(mgr.bindings.tables[4][279] == mgr.bindings.tables[0][20]);
        assert(mgr.bindings.tables[5][11] == mgr.bindings.tables[0][31]);
        assert(mgr.bindings.tables[5][279] == mgr.bindings.tables[0][31]);

        // All 54 individual overrides match their exact tables[0][src_column] pointers.
        for (std::size_t i = 0u; i != kShaderFinalizeOverrideCount; ++i) {
            const ShaderFinalizeOverride* ov = get_shader_finalize_override(i);
            assert(mgr.bindings.tables[ov->dst_table][ov->dst_column] ==
                   mgr.bindings.tables[0][ov->src_column]);
        }

        // End-to-end link: setup_shaders with finalize_shaders == nullptr invokes finalize_shaders.
        struct LinkEnv {
            std::size_t pairs_created = 0u;
            std::size_t finalize_allocs = 0u;
            ShaderBinding dummy{};
        } link_env{};
        ShaderManager linked_mgr{};
        ShaderSetupHooks shooks{};
        shooks.user_data = &link_env;
        shooks.create_pair_override = [](ShaderRecord&, std::uint32_t, std::uint32_t,
                                         std::uint32_t, void* ud) -> bool {
            ++static_cast<LinkEnv*>(ud)->pairs_created;
            return true;
        };
        shooks.finalize_hooks.user_data = &link_env;
        shooks.finalize_hooks.allocate_shader = [](std::size_t, void* ud) -> void* {
            auto* e = static_cast<LinkEnv*>(ud);
            ++e->finalize_allocs;
            return &e->dummy;
        };
        shooks.finalize_hooks.construct_shader = [](const ShaderFinalizeDescriptor&,
                                                    void* storage,
                                                    ShaderBinding*,
                                                    ShaderManager&,
                                                    void*) -> ShaderBinding* {
            return static_cast<ShaderBinding*>(storage);
        };
        assert(setup_shaders(linked_mgr, shooks));
        assert(link_env.pairs_created == kShaderSetupCount);
        assert(link_env.finalize_allocs == kShaderFinalizeCount);
        assert(linked_mgr.bindings.tables[0][1] == &link_env.dummy);
        assert(linked_mgr.bindings.tables[5][104] == &link_env.dummy);
    }

    std::cout << "PASS: subsystems/render all 111 shader, device, window, buffer, query, graphics-vector, message-pump, model-viewer, record-container, shutdown, config, target, restore, sampler-bias, viewport, display-mode, frame-interval, screenshot, error-messaging, startup, capabilities, vertex-declaration, device-release, texture-flush, EADB, shader-setup, shader-common-parameters, shader-finalize, and application-frame suites\n";
    return 0;
}

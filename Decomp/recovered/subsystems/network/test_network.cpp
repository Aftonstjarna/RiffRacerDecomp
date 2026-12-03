#include "network.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

using namespace rr::recovered;
using namespace rr::recovered::network;

struct ReallocRecord {
    int calls = 0;
    std::uint32_t last_capacity = 0;
    std::uint32_t seen_begin = 1;
    std::uint32_t seen_end = 1;
    std::uint32_t seen_cap_end = 1;
};

void hook_reallocate_u32(VectorHeader32& items, std::uint32_t new_capacity, void* user_data) {
    auto* rec = static_cast<ReallocRecord*>(user_data);
    ++rec->calls;
    rec->last_capacity = new_capacity;
    rec->seen_begin = items.begin;
    rec->seen_end = items.end;
    rec->seen_cap_end = items.capacity_end;
    items.begin = 0x2000u;
    items.end = 0x2000u;
    items.capacity_end = 0x2000u + new_capacity * 4u;
}

void test_cloud_storage_prefills_and_gaps() {
    for (std::uint8_t fill : {std::uint8_t{0x00}, std::uint8_t{0xff}, std::uint8_t{0xa5}}) {
        WsNetworkCloudStorage obj{};
        std::memset(static_cast<void*>(&obj), fill, sizeof(obj));
        init_cloud_storage(obj);

        assert(obj.primary_vtable == kCloudStoragePrimaryVtable);
        assert(obj.save_device_vtable == kCloudStorageSaveDeviceVtable);
        assert(obj.save_device_enabled == 1u);
        assert(obj.interface_vtable == kCloudStorageInterfaceVtable);
        assert(obj.state10 == 0u && obj.state14 == 0u && obj.state18 == 0u &&
               obj.state1c == 0u && obj.state20 == 0u);
        assert(obj.text.capacity == 15u);
        assert(obj.text.length == 0u);
        assert(obj.text.buffer[0] == 0u);
        assert(obj.flag3c == 0u);

        // Reserved gaps and inline text tail bytes 1..15 remain untouched.
        for (std::size_t i = 0; i < 3; ++i) {
            assert(obj.reserved09[i] == fill);
            assert(obj.reserved3d[i] == fill);
        }
        for (std::size_t i = 1; i < 16; ++i) {
            assert(obj.text.buffer[i] == fill);
        }
    }
}

void test_network_http_init() {
    WsNetworkHttp obj{};
    obj.vtable_identity = 0xdeadbeefu;
    obj.items = {0x100u, 0x200u, 0x300u};

    ReallocRecord rec{};
    WsNetworkHttp* ret = init_network_http(obj, &hook_reallocate_u32, &rec);
    assert(ret == &obj);
    assert(obj.vtable_identity == WsNetworkHttp::kPrimaryVtable);
    assert(rec.calls == 1);
    assert(rec.last_capacity == kHttpInitialCapacity);
    // Vector words must be zeroed BEFORE reallocate is called.
    assert(rec.seen_begin == 0u && rec.seen_end == 0u && rec.seen_cap_end == 0u);
    assert(obj.items.begin == 0x2000u);
    assert(obj.items.end == 0x2000u);
    assert(obj.items.capacity_end == 0x2080u);
}

void test_http_connection_reset() {
    for (std::uint8_t fill : {std::uint8_t{0x00}, std::uint8_t{0xff}, std::uint8_t{0x5a}}) {
        for (std::uint32_t value : {0u, 1u, 0xffffffffu, 0x12345678u}) {
            HttpConnection conn{};
            std::memset(static_cast<void*>(&conn), fill, sizeof(conn));
            conn.state_64 = 0x11223344u;
            conn.buffer = {0x00401000u, 0x00401234u, 0x00402000u};
            conn.flag_d0 = 0u;
            conn.value_d4 = 0x87654321u;

            HttpConnection before = conn;
            reset_http_connection(conn, value);

            assert(conn.state_64 == 0u);
            assert(conn.buffer.begin == before.buffer.begin);
            assert(conn.buffer.end == before.buffer.begin);
            assert(conn.buffer.capacity_end == before.buffer.capacity_end);
            assert(conn.flag_d0 == 1u);
            assert(conn.value_d4 == value);

            const auto* raw_before = reinterpret_cast<const std::uint8_t*>(&before);
            const auto* raw_after = reinterpret_cast<const std::uint8_t*>(&conn);
            for (std::size_t off = 0; off < sizeof(HttpConnection); ++off) {
                const bool modified =
                    (off >= 0x64 && off < 0x68) ||
                    (off >= 0xc4 && off < 0xc8) ||
                    (off == 0xd0) ||
                    (off >= 0xd4 && off < 0xd8);
                if (!modified) {
                    assert(raw_after[off] == raw_before[off]);
                }
            }
        }
    }
}

InlineNarrowText make_inline_text(const char* s) {
    InlineNarrowText t{};
    std::memset(t.buffer, 0xa5, sizeof(t.buffer));
    const std::size_t len = std::strlen(s);
    assert(len < 16u);
    std::memcpy(t.buffer, s, len + 1u);
    t.length = static_cast<std::uint32_t>(len);
    t.capacity = 15u;
    return t;
}

struct EraseSpy {
    int calls = 0;
    std::uint32_t offset = 0;
    std::uint32_t count = 0;
    int out_of_range_calls = 0;
    char* switch_to_inline_text = nullptr;
};

InlineNarrowText* hook_erase_spy(InlineNarrowText& text,
                                 std::uint32_t offset,
                                 std::uint32_t count,
                                 void* user_data) {
    auto* spy = static_cast<EraseSpy*>(user_data);
    ++spy->calls;
    spy->offset = offset;
    spy->count = count;
    if (spy->switch_to_inline_text != nullptr) {
        const std::size_t len = std::strlen(spy->switch_to_inline_text);
        std::memcpy(text.buffer, spy->switch_to_inline_text, len + 1u);
        text.length = static_cast<std::uint32_t>(len);
        text.capacity = 15u;
    }
    return &text;
}

void hook_out_of_range(const char*, void* user_data) {
    auto* spy = static_cast<EraseSpy*>(user_data);
    ++spy->out_of_range_calls;
}

void test_http_response_string_erase_range() {
    // Inline middle erase.
    {
        InlineNarrowText t = make_inline_text("abcdef");
        char* base = narrow_text_data(t);
        char* it = erase_response_string_range(t, base + 1, base + 4);
        assert(it == base + 1);
        assert(t.length == 3u);
        assert(std::strcmp(narrow_text_data(t), "aef") == 0);
    }

    // Null last with offset < length is a no-op (does not rewrite nonzero terminator).
    {
        InlineNarrowText t = make_inline_text("hello");
        char* base = narrow_text_data(t);
        base[t.length] = 0x5a;
        char* it = erase_response_string_range(t, base + 2, nullptr);
        assert(it == base + 2);
        assert(t.length == 5u);
        assert(base[5] == 0x5a);
    }

    // Null last with offset == length rewrites terminator to NUL.
    {
        InlineNarrowText t = make_inline_text("hello");
        char* base = narrow_text_data(t);
        base[t.length] = 0x5a;
        char* it = erase_response_string_range(t, base + 5, nullptr);
        assert(it == base + 5);
        assert(t.length == 5u);
        assert(base[5] == '\0');
    }

    // Reversed pair wraps count modulo 2^32 and truncates suffix.
    {
        InlineNarrowText t = make_inline_text("abcdef");
        char* base = narrow_text_data(t);
        char* it = erase_response_string_range(t, base + 4, base + 1);
        assert(it == base + 4);
        assert(t.length == 4u);
        assert(std::strcmp(narrow_text_data(t), "abcd") == 0);
    }

    // Null first with non-null last yields offset=0 and huge count -> clears string.
    {
        char heap_buf[32]{};
        std::memcpy(heap_buf, "HTTP/1.1 200 OK", 16);
        InlineNarrowText t{};
        set_narrow_text_heap(t, heap_buf, 15u, 31u);
        char* it = erase_response_string_range(t, nullptr, heap_buf + 4);
        assert(it == heap_buf);
        assert(t.length == 0u);
        assert(heap_buf[0] == '\0');
    }

    // Both null -> offset=0, count=0; leaves non-empty string untouched.
    {
        InlineNarrowText t = make_inline_text("keep");
        char* base = narrow_text_data(t);
        char* it = erase_response_string_range(t, nullptr, nullptr);
        assert(it == base);
        assert(t.length == 4u);
        assert(std::strcmp(base, "keep") == 0);
    }

    // Offset > length triggers out_of_range and leaves string untouched.
    {
        InlineNarrowText t = make_inline_text("abc");
        char* base = narrow_text_data(t);
        EraseSpy spy{};
        HttpResponseStringHooks hooks{nullptr, &hook_out_of_range, &spy};
        char* it = erase_response_string_range(t, base + 4, base + 4, hooks);
        assert(it == nullptr);
        assert(spy.out_of_range_calls == 1);
        assert(t.length == 3u);
        assert(std::strcmp(base, "abc") == 0);
    }

    // Reloads active storage pointer after erase hook mutates capacity/storage.
    {
        char heap_buf[32]{};
        std::memcpy(heap_buf, "0123456789abcdef0123", 21);
        InlineNarrowText t{};
        set_narrow_text_heap(t, heap_buf, 20u, 31u);
        char inline_after[] = "ab";
        EraseSpy spy{};
        spy.switch_to_inline_text = inline_after;
        HttpResponseStringHooks hooks{&hook_erase_spy, nullptr, &spy};
        char* it = erase_response_string_range(t, heap_buf + 2, heap_buf + 18, hooks);
        assert(spy.calls == 1);
        assert(spy.offset == 2u);
        assert(spy.count == 16u);
        assert(it == reinterpret_cast<char*>(t.buffer) + 2);
    }
}

struct HeaderAppendSpy {
    int append_calls = 0;
    int insert_calls = 0;
    int move_calls = 0;
    InlineNarrowText* last_dst = nullptr;
    const InlineNarrowText* last_src = nullptr;
    std::uint32_t last_dst_pos = 0;
    std::uint32_t last_src_pos = 0;
    std::uint32_t last_count = 0;
    InlineNarrowText* move_source = nullptr;
};

InlineNarrowText* spy_append(InlineNarrowText& dst,
                             const InlineNarrowText& src,
                             std::uint32_t pos,
                             std::uint32_t count,
                             void* user_data) {
    auto* spy = static_cast<HeaderAppendSpy*>(user_data);
    ++spy->append_calls;
    spy->last_dst = &dst;
    spy->last_src = &src;
    spy->last_src_pos = pos;
    spy->last_count = count;
    return &dst;
}

InlineNarrowText* spy_insert(InlineNarrowText& dst,
                             std::uint32_t dst_pos,
                             const InlineNarrowText& src,
                             std::uint32_t src_pos,
                             std::uint32_t count,
                             void* user_data) {
    auto* spy = static_cast<HeaderAppendSpy*>(user_data);
    ++spy->insert_calls;
    spy->last_dst = &dst;
    spy->last_dst_pos = dst_pos;
    spy->last_src = &src;
    spy->last_src_pos = src_pos;
    spy->last_count = count;
    return &dst;
}

InlineNarrowText* spy_move(InlineNarrowText& dst, InlineNarrowText& src, void* user_data) {
    auto* spy = static_cast<HeaderAppendSpy*>(user_data);
    ++spy->move_calls;
    spy->move_source = &src;
    return &dst;
}

void test_http_request_header_append() {
    // Path 1: right.length <= left_spare -> append into left, move-construct to output.
    {
        InlineNarrowText left = make_inline_text("Host: ");
        InlineNarrowText right = make_inline_text("example");
        InlineNarrowText out{};
        InlineNarrowText* ret = http_request_header_append(&out, &left, &right);
        assert(ret == &out);
        assert(out.capacity == 15u);
        assert(out.length == 13u);
        assert(std::strcmp(narrow_text_data(out), "Host: example") == 0);
        // left was move-consumed; right remains untouched.
        assert(left.length == 0u && left.capacity == 15u && left.buffer[0] == 0u);
        assert(right.length == 7u && std::strcmp(narrow_text_data(right), "example") == 0);
    }

    // Path 2: right.length > left_spare && right_spare >= left.length -> insert left into right.
    {
        char right_buf[64]{};
        std::memcpy(right_buf, "example.com\r\n", 14);
        InlineNarrowText left = make_inline_text("Host: ");
        InlineNarrowText right{};
        set_narrow_text_heap(right, right_buf, 13u, 63u);
        InlineNarrowText out{};

        InlineNarrowText* ret = http_request_header_append(&out, &left, &right);
        assert(ret == &out);
        assert(out.capacity == 63u);
        assert(out.length == 19u);
        assert(narrow_text_data(out) == right_buf);
        assert(std::strcmp(right_buf, "Host: example.com\r\n") == 0);
        // Heap pointer was moved out of right; left remains intact.
        assert(right.capacity == 15u && right.length == 0u);
        assert(left.length == 6u && std::strcmp(narrow_text_data(left), "Host: ") == 0);
    }

    // Path 3: neither has spare -> growth fallback calls append_substring (not insert).
    {
        InlineNarrowText left = make_inline_text("0123456789");
        InlineNarrowText right = make_inline_text("abcdefghij");
        InlineNarrowText out{};

        // Without hook, non-growing fallback refuses overflow cleanly.
        assert(http_request_header_append(&out, &left, &right) == nullptr);

        // With hook, verifies append_substring(left, right, 0, UINT32_MAX) -> move_construct.
        HeaderAppendSpy spy{};
        HttpHeaderAppendHooks hooks{&spy_append, &spy_insert, &spy_move, &spy};
        InlineNarrowText* ret = http_request_header_append(&out, &left, &right, hooks);
        assert(ret == &out);
        assert(spy.append_calls == 1);
        assert(spy.insert_calls == 0);
        assert(spy.move_calls == 1);
        assert(spy.last_dst == &left);
        assert(spy.last_src == &right);
        assert(spy.last_src_pos == 0u);
        assert(spy.last_count == 0xffffffffu);
        assert(spy.move_source == &left);
    }

    // Boundary: right.length > left_spare && right_spare == left.length takes insert path.
    {
        InlineNarrowText left = make_inline_text("12345");          // spare = 10
        InlineNarrowText right = make_inline_text("12345678901");   // len = 11 > 10, spare = 4? No, cap 15 -> spare 4.
        char right_buf[20]{};
        std::memcpy(right_buf, "123456789012345", 16);
        set_narrow_text_heap(right, right_buf, 15u, 20u); // spare = 5 == left.length
        InlineNarrowText out{};

        HeaderAppendSpy spy{};
        HttpHeaderAppendHooks hooks{&spy_append, &spy_insert, &spy_move, &spy};
        InlineNarrowText* ret = http_request_header_append(&out, &left, &right, hooks);
        assert(ret == &out);
        assert(spy.insert_calls == 1);
        assert(spy.append_calls == 0);
        assert(spy.last_dst == &right);
        assert(spy.last_dst_pos == 0u);
        assert(spy.last_src == &left);
        assert(spy.last_src_pos == 0u);
        assert(spy.last_count == 0xffffffffu);
        assert(spy.move_source == &right);
    }

    // Null arguments rejected safely.
    {
        InlineNarrowText a = make_inline_text("a");
        InlineNarrowText b = make_inline_text("b");
        InlineNarrowText out{};
        assert(http_request_header_append(nullptr, &a, &b) == nullptr);
        assert(http_request_header_append(&out, nullptr, &b) == nullptr);
        assert(http_request_header_append(&out, &a, nullptr) == nullptr);
    }
}

void test_cloud_device_select() {
    WsNetworkCloudStorage storage{};
    std::memset(static_cast<void*>(&storage), 0x7e, sizeof(storage));
    WsNetworkCloudStorage snapshot = storage;

    int local_sentinel = 0;
    CloudDeviceSelectionState state{};
    state.local_device = &local_sentinel;
    state.active_device = nullptr;

    // use_cloud != 0 and non-null storage selects &storage.save_device_vtable (+0x04).
    void* sel = select_cloud_device(state, &storage, 1u);
    assert(sel == static_cast<void*>(&storage.save_device_vtable));
    assert(state.active_device == static_cast<void*>(&storage.save_device_vtable));
    assert(std::memcmp(&storage, &snapshot, sizeof(storage)) == 0);

    // Non-one nonzero low byte (0x80) also selects cloud subobject.
    sel = select_cloud_device(state, &storage, 0x80u);
    assert(sel == static_cast<void*>(&storage.save_device_vtable));

    // use_cloud == 0 falls back to local_device.
    sel = select_cloud_device(state, &storage, 0u);
    assert(sel == &local_sentinel);
    assert(state.active_device == &local_sentinel);

    // Null storage falls back to local_device even if use_cloud != 0.
    state.active_device = nullptr;
    sel = select_cloud_device(state, nullptr, 1u);
    assert(sel == &local_sentinel);

    // 32-bit address wraparound cases.
    state.local_device_address = 0x00abcdefu;
    assert(select_cloud_device_address(state, 0x00100000u, 1u) == 0x00100004u);
    assert(select_cloud_device_address(state, 0x00000000u, 1u) == 0x00abcdefu);
    assert(select_cloud_device_address(state, 0xfffffffcu, 1u) == 0x00abcdefu);
    assert(select_cloud_device_address(state, 0xfffffffdu, 1u) == 0x00000001u);
    assert(select_cloud_device_address(state, 0x00100000u, 0u) == 0x00abcdefu);
}

struct AppServiceSpy {
    int publish_calls = 0;
    int clear_calls = 0;
    ApplicationService* published_ptr = nullptr;
    std::uint32_t vtable_at_publish = 0;
    std::uint32_t vtable_at_clear = 0;
    std::uint32_t field_3c_at_clear = 0;
    std::size_t cleared_bytes = 0;
    int clear_value = -1;
};

void spy_publish_service(ApplicationService* service, void* user_data) {
    auto* spy = static_cast<AppServiceSpy*>(user_data);
    ++spy->publish_calls;
    spy->published_ptr = service;
    spy->vtable_at_publish = service->vtable_address;
}

void spy_clear_service_buffer(void* dst, int value, std::size_t bytes, void* user_data) {
    auto* spy = static_cast<AppServiceSpy*>(user_data);
    ++spy->clear_calls;
    spy->cleared_bytes = bytes;
    spy->clear_value = value;
    auto* service = spy->published_ptr;
    spy->vtable_at_clear = service->vtable_address;
    spy->field_3c_at_clear = service->field_3c;
    std::memset(dst, value, bytes);
}

void test_application_service_construct() {
    assert(construct_application_service(nullptr) == nullptr);

    for (std::uint8_t fill : {std::uint8_t{0x00}, std::uint8_t{0xff}, std::uint8_t{0xa5}}) {
        ApplicationService svc{};
        std::memset(static_cast<void*>(&svc), fill, sizeof(svc));

        ApplicationService* singleton = nullptr;
        AppServiceSpy spy{};
        ApplicationServiceHooks hooks{
            &singleton,
            &spy_publish_service,
            &spy_clear_service_buffer,
            &spy,
        };

        ApplicationService* ret = construct_application_service(&svc, hooks);
        assert(ret == &svc);
        assert(singleton == &svc);
        assert(spy.publish_calls == 1);
        assert(spy.published_ptr == &svc);
        // Published before scalar init; cleared after scalar init.
        assert(spy.vtable_at_publish ==
               (static_cast<std::uint32_t>(fill) * 0x01010101u));
        assert(spy.clear_calls == 1);
        assert(spy.cleared_bytes == 0x100u);
        assert(spy.clear_value == 0);
        assert(spy.vtable_at_clear == kApplicationServiceVtable);
        assert(spy.field_3c_at_clear == kApplicationServiceField3cInit);

        assert(svc.vtable_address == kApplicationServiceVtable);
        assert(svc.field_14 == 1u);
        assert(svc.field_3c == kApplicationServiceField3cInit);
        assert(svc.field_140 == 0u);
        assert(svc.field_144 == 0u);
        for (std::uint32_t word : svc.fields_04_10) {
            assert(word == 0u);
        }
        for (std::uint32_t word : svc.fields_18_38) {
            assert(word == 0u);
        }
        for (std::uint8_t b : svc.buffer) {
            assert(b == 0u);
        }
        for (std::uint8_t b : svc.untouched_141_143) {
            assert(b == fill);
        }
    }

    // Default hooks (std::memset fallback).
    ApplicationService svc{};
    std::memset(static_cast<void*>(&svc), 0x5a, sizeof(svc));
    assert(construct_application_service(&svc) == &svc);
    for (std::uint8_t b : svc.buffer) {
        assert(b == 0u);
    }
    for (std::uint8_t b : svc.untouched_141_143) {
        assert(b == 0x5au);
    }
}

struct StartupSpy {
    int alloc_calls = 0;
    int construct_calls = 0;
    std::size_t last_alloc_bytes = 0;
    bool fail_alloc = false;
    void* raw_storage = nullptr;
    void* constructed_return = nullptr;
    void* seen_construct_arg = nullptr;
};

void* spy_startup_alloc(std::size_t bytes, void* user_data) {
    auto* spy = static_cast<StartupSpy*>(user_data);
    ++spy->alloc_calls;
    spy->last_alloc_bytes = bytes;
    return spy->fail_alloc ? nullptr : spy->raw_storage;
}

void* spy_startup_construct(void* memory, void* user_data) {
    auto* spy = static_cast<StartupSpy*>(user_data);
    ++spy->construct_calls;
    spy->seen_construct_arg = memory;
    return (spy->constructed_return != nullptr) ? spy->constructed_return : memory;
}

void test_startup_singletons() {
    // 1. object_5cfb10: StartupWorkerObject (0x14 bytes).
    {
        alignas(StartupWorkerObject) std::uint8_t buf[kStartupWorkerSize]{};
        std::memset(buf, 0xaa, sizeof(buf));
        StartupSpy spy{};
        spy.raw_storage = buf;

        StartupWorkerObject* slot = nullptr;
        StartupWorkerHooks hooks{&slot, &spy_startup_alloc, &spy};

        // Null slot -> no allocation.
        assert(ensure_startup_worker_singleton(StartupWorkerHooks{nullptr, &spy_startup_alloc, &spy}) ==
               nullptr);
        assert(spy.alloc_calls == 0);

        // Allocation failure clears slot to nullptr.
        spy.fail_alloc = true;
        assert(ensure_startup_worker_singleton(hooks) == nullptr);
        assert(slot == nullptr);
        assert(spy.alloc_calls == 1);
        assert(spy.last_alloc_bytes == kStartupWorkerSize);

        // Successful initialization sets all 5 fields and populates slot.
        spy.fail_alloc = false;
        StartupWorkerObject* created = ensure_startup_worker_singleton(hooks);
        assert(created != nullptr);
        assert(created == slot);
        assert(spy.alloc_calls == 2);
        assert(created->vtable_address == kStartupWorkerVtable);
        assert(created->field_04 == 1u);
        assert(created->field_08 == 0u);
        assert(created->field_0c == 0u);
        assert(created->field_10 == kEmptyNarrowLiteralVa);

        // Subsequent call short-circuits without allocating.
        StartupWorkerObject* second = ensure_startup_worker_singleton(hooks);
        assert(second == created);
        assert(spy.alloc_calls == 2);
    }

    // 2. object_5cfb60 (0x0bbc), object_5cfbe0 (0x00f4), object_5cfc60 (0x44).
    struct Case {
        void* (*fn)(const StartupSingletonHooks&);
        std::size_t expected_bytes;
    };
    const Case cases[] = {
        {&ensure_startup_graphics_singleton, kStartupGraphicsSize},
        {&ensure_startup_stage_singleton, kStartupStageSize},
        {&ensure_startup_save_device_singleton, kStartupSaveDeviceSize},
    };

    for (const Case& c : cases) {
        alignas(16) std::uint8_t raw_buf[kStartupGraphicsSize]{};
        alignas(16) std::uint8_t alt_ret[16]{};

        StartupSpy spy{};
        spy.raw_storage = raw_buf;
        void* slot = nullptr;
        StartupSingletonHooks hooks{&slot, &spy_startup_alloc, &spy_startup_construct, &spy};

        // Null slot -> no allocation, no constructor call.
        assert(c.fn(StartupSingletonHooks{nullptr, &spy_startup_alloc, &spy_startup_construct, &spy}) ==
               nullptr);
        assert(spy.alloc_calls == 0 && spy.construct_calls == 0);

        // Allocation failure -> slot = nullptr, no constructor call.
        spy.fail_alloc = true;
        assert(c.fn(hooks) == nullptr);
        assert(slot == nullptr);
        assert(spy.alloc_calls == 1);
        assert(spy.last_alloc_bytes == c.expected_bytes);
        assert(spy.construct_calls == 0);

        // Successful allocation + constructor return propagation.
        spy.fail_alloc = false;
        spy.constructed_return = alt_ret;
        void* created = c.fn(hooks);
        assert(created == alt_ret);
        assert(slot == alt_ret);
        assert(spy.alloc_calls == 2);
        assert(spy.last_alloc_bytes == c.expected_bytes);
        assert(spy.construct_calls == 1);
        assert(spy.seen_construct_arg == raw_buf);

        // Already initialized -> short-circuit without allocating or constructing.
        void* again = c.fn(hooks);
        assert(again == alt_ret);
        assert(spy.alloc_calls == 2);
        assert(spy.construct_calls == 1);

        // Default construct == nullptr stores raw pointer directly.
        slot = nullptr;
        StartupSingletonHooks no_ctor_hooks{&slot, &spy_startup_alloc, nullptr, &spy};
        assert(c.fn(no_ctor_hooks) == raw_buf);
        assert(slot == raw_buf);
        assert(spy.alloc_calls == 3);
        assert(spy.construct_calls == 1);
    }
}

} // namespace

int main() {
    test_cloud_storage_prefills_and_gaps();
    test_network_http_init();
    test_http_connection_reset();
    test_http_response_string_erase_range();
    test_http_request_header_append();
    test_cloud_device_select();
    test_application_service_construct();
    test_startup_singletons();
    std::printf("PASS: test-network\n");
    return 0;
}

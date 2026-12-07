#include "network.hpp"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <utility>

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

struct PrefixSpy {
    int reserve_calls = 0;
    std::uint32_t last_reserve_cap = 0;
    bool last_reserve_trim = false;
    bool reserve_result = true;
    int append_range_calls = 0;
    int append_sub_calls = 0;
    char heap_buf[64]{};
    bool switch_to_heap = false;
    std::uint32_t heap_capacity = 63u;
};

bool spy_prefix_reserve(InlineNarrowText& text,
                        std::uint32_t new_capacity,
                        bool trim,
                        void* user_data) {
    auto* spy = static_cast<PrefixSpy*>(user_data);
    ++spy->reserve_calls;
    spy->last_reserve_cap = new_capacity;
    spy->last_reserve_trim = trim;
    if (!spy->reserve_result) {
        return false;
    }
    if (spy->switch_to_heap) {
        std::memset(spy->heap_buf, 0x55, sizeof(spy->heap_buf));
        set_narrow_text_heap(text, spy->heap_buf, text.length, spy->heap_capacity);
    }
    return true;
}

InlineNarrowText* spy_prefix_append_range(InlineNarrowText& dst,
                                          const char* ptr,
                                          std::uint32_t count,
                                          void* user_data) {
    auto* spy = static_cast<PrefixSpy*>(user_data);
    ++spy->append_range_calls;
    char* const data = narrow_text_data(dst);
    assert(data != nullptr);
    assert(dst.length + count <= dst.capacity);
    std::memcpy(data + dst.length, ptr, count);
    dst.length += count;
    data[dst.length] = '\0';
    return &dst;
}

InlineNarrowText* spy_prefix_append_sub(InlineNarrowText& dst,
                                        const InlineNarrowText& src,
                                        std::uint32_t pos,
                                        std::uint32_t count,
                                        void* user_data) {
    auto* spy = static_cast<PrefixSpy*>(user_data);
    ++spy->append_sub_calls;
    assert(pos == 0u && count == 0xffffffffu);
    char* const dst_data = narrow_text_data(dst);
    const char* const src_data = narrow_text_data(src);
    assert(dst_data != nullptr && src_data != nullptr);
    assert(dst.length + src.length <= dst.capacity);
    std::memcpy(dst_data + dst.length, src_data, src.length);
    dst.length += src.length;
    dst_data[dst.length] = '\0';
    return &dst;
}

void test_http_string_prefix_construct() {
    // Null guards.
    {
        InlineNarrowText out{};
        InlineNarrowText suffix = make_inline_text("abc");
        assert(construct_http_string_prefix(nullptr, "p", &suffix) == nullptr);
        assert(construct_http_string_prefix(&out, nullptr, &suffix) == nullptr);
        assert(construct_http_string_prefix(&out, "p", nullptr) == nullptr);
    }

    // Default inline concatenation.
    {
        InlineNarrowText out{};
        std::memset(out.buffer, 0xaa, sizeof(out.buffer));
        InlineNarrowText suffix = make_inline_text("host");
        InlineNarrowText* ret = construct_http_string_prefix(&out, "http://", &suffix);
        assert(ret == &out);
        assert(out.capacity == 15u);
        assert(out.length == 11u);
        assert(std::strcmp(narrow_text_data(out), "http://host") == 0);
    }

    // Exact capacity match (required == 15) skips reserve call.
    {
        InlineNarrowText out{};
        InlineNarrowText suffix = make_inline_text("1234567890");
        PrefixSpy spy{};
        HttpStringPrefixHooks hooks{&spy_prefix_reserve, &spy_prefix_append_range,
                                    &spy_prefix_append_sub, &spy};
        construct_http_string_prefix(&out, "abcde", &suffix, hooks);
        assert(spy.reserve_calls == 0);
        assert(spy.append_range_calls == 1);
        assert(spy.append_sub_calls == 1);
        assert(out.length == 15u);
        assert(std::strcmp(narrow_text_data(out), "abcde1234567890") == 0);
    }

    // Heap promotion when required > 15: verifies trim=true and post-reserve NUL write.
    {
        InlineNarrowText out{};
        InlineNarrowText suffix = make_inline_text("/api/v1/tracks");
        PrefixSpy spy{};
        spy.switch_to_heap = true;
        HttpStringPrefixHooks hooks{&spy_prefix_reserve, &spy_prefix_append_range,
                                    &spy_prefix_append_sub, &spy};
        InlineNarrowText* ret = construct_http_string_prefix(&out, "https://riff", &suffix, hooks);
        assert(ret == &out);
        assert(spy.reserve_calls == 1);
        assert(spy.last_reserve_cap == 26u);
        assert(spy.last_reserve_trim);
        assert(out.capacity == 63u);
        assert(out.length == 26u);
        assert(narrow_text_data(out) == spy.heap_buf);
        assert(std::strcmp(spy.heap_buf, "https://riff/api/v1/tracks") == 0);
    }

    // Empty prefix + reserve returning false still appends suffix.
    {
        InlineNarrowText out{};
        InlineNarrowText suffix = make_inline_text("ok");
        PrefixSpy spy{};
        spy.reserve_result = false;
        HttpStringPrefixHooks hooks{&spy_prefix_reserve, &spy_prefix_append_range,
                                    &spy_prefix_append_sub, &spy};
        construct_http_string_prefix(&out, "", &suffix, hooks);
        assert(spy.reserve_calls == 1);
        assert(spy.last_reserve_cap == 2u);
        assert(out.length == 2u);
        assert(std::strcmp(narrow_text_data(out), "ok") == 0);
    }
}

struct ParseOpenSpy {
    alignas(16) std::uint8_t buf_bootstrap[kNetworkBootstrapObjectSize]{};
    alignas(16) std::uint8_t buf_service[kNetworkServiceObjectSize]{};
    alignas(16) std::uint8_t buf_cloud[sizeof(WsNetworkCloudStorage)]{};
    alignas(16) std::uint8_t buf_http[sizeof(WsNetworkHttp)]{};
    int alloc_calls = 0;
    std::size_t alloc_sizes[8]{};
    int fail_mask = 0;
    int service_ctor_calls = 0;
    void* service_ctor_arg = nullptr;
    int http_realloc_calls = 0;
    std::uint32_t http_realloc_cap = 0;
    int import_calls = 0;
};

void* spy_parse_alloc(std::size_t bytes, void* user_data) {
    auto* spy = static_cast<ParseOpenSpy*>(user_data);
    const int idx = spy->alloc_calls++;
    if (idx < 8) {
        spy->alloc_sizes[idx] = bytes;
    }
    if ((spy->fail_mask & (1 << idx)) != 0) {
        return nullptr;
    }
    if (bytes == kNetworkBootstrapObjectSize) {
        return spy->buf_bootstrap;
    }
    if (bytes == kNetworkServiceObjectSize) {
        return spy->buf_service;
    }
    if (bytes == sizeof(WsNetworkCloudStorage)) {
        return spy->buf_cloud;
    }
    if (bytes == sizeof(WsNetworkHttp)) {
        return spy->buf_http;
    }
    return nullptr;
}

void* spy_service_ctor(void* raw, void* user_data) {
    auto* spy = static_cast<ParseOpenSpy*>(user_data);
    ++spy->service_ctor_calls;
    spy->service_ctor_arg = raw;
    return raw;
}

void spy_parse_http_realloc(VectorHeader32& items, std::uint32_t cap, void* user_data) {
    auto* spy = static_cast<ParseOpenSpy*>(user_data);
    ++spy->http_realloc_calls;
    spy->http_realloc_cap = cap;
    items.begin = 0x4000u;
    items.end = 0x4000u;
    items.capacity_end = 0x4000u + cap * 4u;
}

void spy_parse_open_import(void* user_data) {
    auto* spy = static_cast<ParseOpenSpy*>(user_data);
    ++spy->import_calls;
}

void test_network_parse_open_and_getters() {
    // Null service getters.
    {
        NetworkParseOpenState empty{};
        assert(get_network_service_singleton(empty) == nullptr);
        assert(get_network_service_secondary_interface(empty) == nullptr);
    }

    // Full initialization of all 4 singletons + import call.
    {
        NetworkParseOpenState state{};
        ParseOpenSpy spy{};
        NetworkParseOpenHooks hooks{};
        hooks.allocate = &spy_parse_alloc;
        hooks.construct_service = &spy_service_ctor;
        hooks.reallocate_http_items = &spy_parse_http_realloc;
        hooks.network_parse_open_import = &spy_parse_open_import;
        hooks.user_data = &spy;

        open_network_parse_services(state, hooks);

        assert(spy.alloc_calls == 4);
        assert(spy.alloc_sizes[0] == kNetworkBootstrapObjectSize);
        assert(spy.alloc_sizes[1] == kNetworkServiceObjectSize);
        assert(spy.alloc_sizes[2] == sizeof(WsNetworkCloudStorage));
        assert(spy.alloc_sizes[3] == sizeof(WsNetworkHttp));

        assert(state.bootstrap_bfcd38 != nullptr);
        assert(state.bootstrap_c0d57c == state.bootstrap_bfcd38);
        assert(state.bootstrap_bfcd38->vtable_address == kNetworkBootstrapVtable);
        assert(state.bootstrap_bfcd38->field_04 == 0u);

        assert(spy.service_ctor_calls == 1);
        assert(spy.service_ctor_arg == spy.buf_service);
        assert(state.service_bfb610 == spy.buf_service);
        assert(get_network_service_singleton(state) == spy.buf_service);
        assert(get_network_service_secondary_interface(state) == spy.buf_service + 4u);

        assert(state.cloud_bfcd30 != nullptr);
        assert(state.cloud_bfcd30->primary_vtable == kCloudStoragePrimaryVtable);
        assert(state.cloud_bfcd30->save_device_vtable == kCloudStorageSaveDeviceVtable);
        assert(state.cloud_bfcd30->save_device_enabled == 1u);

        assert(state.http_c0055c != nullptr);
        assert(state.http_c0055c->vtable_identity == WsNetworkHttp::kPrimaryVtable);
        assert(spy.http_realloc_calls == 1);
        assert(spy.http_realloc_cap == kHttpInitialCapacity);
        assert(spy.import_calls == 1);

        // Second call does not reallocate singletons, still calls import.
        open_network_parse_services(state, hooks);
        assert(spy.alloc_calls == 4);
        assert(spy.service_ctor_calls == 1);
        assert(spy.http_realloc_calls == 1);
        assert(spy.import_calls == 2);
    }

    // Allocation failures leave secondary publish untouched and skip ctors.
    {
        NetworkParseOpenState state{};
        NetworkBootstrapObject sentinel{};
        state.bootstrap_c0d57c = &sentinel;
        ParseOpenSpy spy{};
        spy.fail_mask = 0x0f; // fail all 4 allocations
        NetworkParseOpenHooks hooks{};
        hooks.allocate = &spy_parse_alloc;
        hooks.construct_service = &spy_service_ctor;
        hooks.reallocate_http_items = &spy_parse_http_realloc;
        hooks.network_parse_open_import = &spy_parse_open_import;
        hooks.user_data = &spy;

        open_network_parse_services(state, hooks);
        assert(spy.alloc_calls == 4);
        assert(state.bootstrap_bfcd38 == nullptr);
        assert(state.bootstrap_c0d57c == &sentinel);
        assert(state.service_bfb610 == nullptr);
        assert(state.cloud_bfcd30 == nullptr);
        assert(state.http_c0055c == nullptr);
        assert(spy.service_ctor_calls == 0);
        assert(spy.http_realloc_calls == 0);
        assert(spy.import_calls == 1);
    }
}

struct JsonLookupSpy {
    const JsonTypedNode* node = nullptr;
    const JsonTypedNode32* node32 = nullptr;
    const void* last_container = nullptr;
    const char* last_key = nullptr;
    std::uint32_t last_key32 = 0;
    int calls = 0;
};

const JsonTypedNode* spy_json_lookup(const void* container,
                                     const char* key,
                                     void* user_data) {
    auto* spy = static_cast<JsonLookupSpy*>(user_data);
    ++spy->calls;
    spy->last_container = container;
    spy->last_key = key;
    return spy->node;
}

const JsonTypedNode32* spy_json_lookup32(const void* container,
                                         std::uint32_t key,
                                         void* user_data) {
    auto* spy = static_cast<JsonLookupSpy*>(user_data);
    ++spy->calls;
    spy->last_container = container;
    spy->last_key32 = key;
    return spy->node32;
}

void test_json_typed_accessor() {
    int dummy_container = 0;
    const char* custom_empty = "<empty>";

    // Missing node and null hook -> sentinel.
    {
        JsonLookupSpy spy{};
        JsonTypedAccessorHooks hooks{&spy_json_lookup, custom_empty, &spy};
        assert(read_json_typed_string(&dummy_container, "missing", hooks) == custom_empty);
        assert(spy.calls == 1);
        assert(spy.last_container == &dummy_container);
        assert(std::strcmp(spy.last_key, "missing") == 0);

        JsonTypedAccessorHooks null_hook{nullptr, custom_empty, nullptr};
        assert(read_json_typed_string(&dummy_container, "x", null_hook) == custom_empty);
    }

    // Wrong type tags -> sentinel; type == 2 -> payload.
    {
        JsonTypedNode node{};
        node.payload = "RiffRacer";
        JsonLookupSpy spy{};
        spy.node = &node;
        JsonTypedAccessorHooks hooks{&spy_json_lookup, custom_empty, &spy};

        for (std::uint32_t tag : {0u, 1u, 3u, 0xffffffffu}) {
            node.type = tag;
            assert(read_json_typed_string(&dummy_container, "title", hooks) == custom_empty);
        }
        node.type = kJsonStringTypeTag;
        assert(std::strcmp(read_json_typed_string(&dummy_container, "title", hooks), "RiffRacer") ==
               0);
    }

    // 32-bit address model defaults to kEmptyNarrowLiteralVa (0x009998bc).
    {
        JsonTypedNode32 node32{1u, 0x12345678u};
        JsonLookupSpy spy{};
        spy.node32 = &node32;
        JsonTypedAccessor32Hooks hooks{};
        hooks.lookup = &spy_json_lookup32;
        hooks.user_data = &spy;

        assert(read_json_typed_value32(&dummy_container, 0x42u, hooks) == kEmptyNarrowLiteralVa);
        assert(spy.last_key32 == 0x42u);

        node32.type = kJsonStringTypeTag;
        assert(read_json_typed_value32(&dummy_container, 0x42u, hooks) == 0x12345678u);

        spy.node32 = nullptr;
        assert(read_json_typed_value32(&dummy_container, 0x42u, hooks) == kEmptyNarrowLiteralVa);
    }
}

struct MockConfigFile {
    const char* primary_path = "lang_primary.txt";
    const char* fallback_path = "lang_fallback.txt";
    bool primary_fails = false;
    bool fallback_fails = false;
    bool return_null_handle = false;
    bool fseek_end_fails = false;
    bool fseek_set_fails = false;
    long reported_size = 0;
    const char* data = "";
    std::size_t short_read_override = 0xffffffffu;
    bool alloc_fails = false;

    int open_calls = 0;
    int close_calls = 0;
    int alloc_calls = 0;
    int free_calls = 0;
    const char* last_opened_path = nullptr;
    const char* last_opened_mode = nullptr;
    char custom_buf[128]{};
};

int mock_fopen_s(void** out_file, const char* path, const char* mode, void* user_data) {
    auto* m = static_cast<MockConfigFile*>(user_data);
    ++m->open_calls;
    m->last_opened_path = path;
    m->last_opened_mode = mode;
    if (path == m->primary_path && m->primary_fails) {
        *out_file = nullptr;
        return 2;
    }
    if (path == m->fallback_path && m->fallback_fails) {
        *out_file = nullptr;
        return 2;
    }
    *out_file = m->return_null_handle ? nullptr : static_cast<void*>(m);
    return 0;
}

int mock_fseek(void*, long offset, int origin, void* user_data) {
    auto* m = static_cast<MockConfigFile*>(user_data);
    assert(offset == 0L);
    if (origin == 2) {
        return m->fseek_end_fails ? -1 : 0;
    }
    if (origin == 0) {
        return m->fseek_set_fails ? -1 : 0;
    }
    return -1;
}

long mock_ftell(void*, void* user_data) {
    auto* m = static_cast<MockConfigFile*>(user_data);
    return m->reported_size;
}

std::size_t mock_fread(void* buffer,
                       std::size_t elem_size,
                       std::size_t count,
                       void*,
                       void* user_data) {
    auto* m = static_cast<MockConfigFile*>(user_data);
    assert(elem_size == 1u);
    const std::size_t n =
        (m->short_read_override != 0xffffffffu) ? m->short_read_override : count;
    if (n > 0u) {
        std::memcpy(buffer, m->data, n);
    }
    return n;
}

int mock_fclose(void*, void* user_data) {
    auto* m = static_cast<MockConfigFile*>(user_data);
    ++m->close_calls;
    return 0;
}

void* mock_alloc_array(std::size_t bytes, void* user_data) {
    auto* m = static_cast<MockConfigFile*>(user_data);
    ++m->alloc_calls;
    if (m->alloc_fails || bytes > sizeof(m->custom_buf)) {
        return nullptr;
    }
    return m->custom_buf;
}

void mock_free_array(void* ptr, void* user_data) {
    auto* m = static_cast<MockConfigFile*>(user_data);
    ++m->free_calls;
    assert(ptr == m->custom_buf);
}

void test_lifetime_config_read() {
    static const LifetimeConfigTableEntry kTable[] = {
        {"en_US", 1u, 0u, 0u},
        {"en_GB", 1u, 1u, 0u},
        {"es_MX", 4u, 0u, 1u},
        {nullptr, 0u, 0u, 0u},
    };

    auto make_hooks = [](MockConfigFile& m, bool custom_alloc) {
        LifetimeConfigReadHooks h{};
        h.primary_path = m.primary_path;
        h.fallback_path = m.fallback_path;
        h.open_mode = "rb";
        h.config_table = kTable;
        h.fopen_s = &mock_fopen_s;
        h.fseek = &mock_fseek;
        h.ftell = &mock_ftell;
        h.fread = &mock_fread;
        h.fclose = &mock_fclose;
        if (custom_alloc) {
            h.alloc_array = &mock_alloc_array;
            h.free_array = &mock_free_array;
        }
        h.user_data = &m;
        return h;
    };

    // Primary open succeeds, matches first prefix entry ("en_GB\r\n").
    {
        LifetimeServiceObject obj{};
        obj.config_value_24 = 0x15u;
        obj.config_flag_28 = 0x77u;
        obj.config_flag_29 = 0x88u;
        obj.field_2c = 0x10000u;

        MockConfigFile m{};
        m.data = "en_GB\r\n";
        m.reported_size = 7;

        assert(read_lifetime_config(obj, make_hooks(m, true)));
        assert(m.open_calls == 1);
        assert(m.last_opened_path == m.primary_path);
        assert(m.alloc_calls == 1 && m.free_calls == 1 && m.close_calls == 1);
        assert(obj.config_value_24 == 1u);
        assert(obj.config_flag_28 == 1u);
        assert(obj.config_flag_29 == 0u);
        assert(obj.field_2c == 0x10000u);
    }

    // Primary open fails -> fallback succeeds, uses default C++ allocator, matches "es_MX".
    {
        LifetimeServiceObject obj{};
        MockConfigFile m{};
        m.primary_fails = true;
        m.data = "es_MX";
        m.reported_size = 5;

        assert(read_lifetime_config(obj, make_hooks(m, false)));
        assert(m.open_calls == 2);
        assert(m.last_opened_path == m.fallback_path);
        assert(m.close_calls == 1);
        assert(obj.config_value_24 == 4u);
        assert(obj.config_flag_28 == 0u);
        assert(obj.config_flag_29 == 1u);
    }

    // Both opens fail -> no fclose.
    {
        LifetimeServiceObject obj{};
        MockConfigFile m{};
        m.primary_fails = true;
        m.fallback_fails = true;
        assert(!read_lifetime_config(obj, make_hooks(m, true)));
        assert(m.open_calls == 2 && m.close_calls == 0);
    }

    // Open returns 0 but handle is null -> no fclose.
    {
        LifetimeServiceObject obj{};
        MockConfigFile m{};
        m.return_null_handle = true;
        assert(!read_lifetime_config(obj, make_hooks(m, true)));
        assert(m.open_calls == 1 && m.close_calls == 0);
    }

    // fseek(SEEK_END) fails, ftell <= 0, fseek(SEEK_SET) fails, alloc fails, short read, no match.
    {
        LifetimeServiceObject obj{};
        obj.config_value_24 = 0x15u;

        // fseek end fails
        {
            MockConfigFile m{};
            m.fseek_end_fails = true;
            assert(!read_lifetime_config(obj, make_hooks(m, true)));
            assert(m.close_calls == 1 && m.alloc_calls == 0);
        }
        // ftell == 0
        {
            MockConfigFile m{};
            m.reported_size = 0;
            assert(!read_lifetime_config(obj, make_hooks(m, true)));
            assert(m.close_calls == 1 && m.alloc_calls == 0);
        }
        // fseek set fails
        {
            MockConfigFile m{};
            m.reported_size = 5;
            m.fseek_set_fails = true;
            assert(!read_lifetime_config(obj, make_hooks(m, true)));
            assert(m.close_calls == 1 && m.alloc_calls == 0);
        }
        // alloc fails -> no free_array, still fclose
        {
            MockConfigFile m{};
            m.reported_size = 5;
            m.alloc_fails = true;
            assert(!read_lifetime_config(obj, make_hooks(m, true)));
            assert(m.alloc_calls == 1 && m.free_calls == 0 && m.close_calls == 1);
        }
        // short fread -> frees buffer and closes file
        {
            MockConfigFile m{};
            m.data = "en_US";
            m.reported_size = 5;
            m.short_read_override = 3;
            assert(!read_lifetime_config(obj, make_hooks(m, true)));
            assert(m.alloc_calls == 1 && m.free_calls == 1 && m.close_calls == 1);
        }
        // no table match
        {
            MockConfigFile m{};
            m.data = "xx_YY";
            m.reported_size = 5;
            assert(!read_lifetime_config(obj, make_hooks(m, true)));
            assert(m.alloc_calls == 1 && m.free_calls == 1 && m.close_calls == 1);
        }
        assert(obj.config_value_24 == 0x15u);
    }
}

struct LifetimeDestructSpy {
    LifetimeServiceObject* obj = nullptr;
    int step = 0;
    int events[16]{};
    int event_count = 0;
    int destroy_range_calls = 0;
    std::uint32_t destroyed_begin = 0;
    std::uint32_t destroyed_end = 0;
    int delete_storage_calls = 0;
    std::uint32_t deleted_storage_ptr = 0;
    int delete_object_calls = 0;
    void* deleted_object_ptr = nullptr;
    void* destroyed_member_ptr = nullptr;
};

std::uint32_t spy_wait(std::uint32_t handle, std::uint32_t timeout_ms, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    assert(timeout_ms == kLifetimeWaitInfinite);
    if (spy->event_count == 0) {
        assert(handle == spy->obj->idle_event);
        assert(spy->obj->primary_vtable == kLifetimePrimaryVtable);
        assert(spy->obj->secondary16_vtable == kLifetimeSecondary16Vtable);
        assert(spy->obj->secondary20_vtable == kLifetimeSecondary20Vtable);
        assert(spy->obj->stop_flag == 0u);
        spy->events[spy->event_count++] = 1;
    } else {
        assert(handle == spy->obj->thread_handle);
        assert(spy->obj->stop_flag == 1u);
        spy->events[spy->event_count++] = 4;
    }
    return 0u;
}

std::int32_t spy_reset_event(std::uint32_t handle, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    assert(handle == spy->obj->idle_event);
    assert(spy->obj->stop_flag == 1u);
    spy->events[spy->event_count++] = 2;
    return 1;
}

std::int32_t spy_set_event(std::uint32_t handle, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    assert(handle == spy->obj->wake_event);
    spy->events[spy->event_count++] = 3;
    return 1;
}

void spy_destroy_member(void* member_130, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    spy->destroyed_member_ptr = member_130;
    assert(member_130 == spy->obj->embedded_member_130);
    assert(spy->obj->secondary20_vtable == kLifetimeSecondary20Vtable);
    spy->events[spy->event_count++] = 5;
}

std::int32_t spy_close_handle(std::uint32_t handle, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    assert(handle == spy->obj->thread_handle);
    // Base20 vtable is restored before CloseHandle.
    assert(spy->obj->secondary20_vtable == kLifetimeBase20Vtable);
    spy->events[spy->event_count++] = 6;
    return 1;
}

void spy_destroy_narrow_range(std::uint32_t begin, std::uint32_t end, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    ++spy->destroy_range_calls;
    spy->destroyed_begin = begin;
    spy->destroyed_end = end;
    assert(spy->obj->secondary16_vtable == kLifetimeBase16Vtable);
    assert(spy->obj->primary_vtable == kLifetimeStorageBaseVtable);
    spy->events[spy->event_count++] = 7;
}

void spy_delete_storage(std::uint32_t ptr, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    ++spy->delete_storage_calls;
    spy->deleted_storage_ptr = ptr;
    spy->events[spy->event_count++] = 8;
}

void spy_delete_object(void* obj, void* user_data) {
    auto* spy = static_cast<LifetimeDestructSpy*>(user_data);
    ++spy->delete_object_calls;
    spy->deleted_object_ptr = obj;
    spy->events[spy->event_count++] = 9;
}

void test_lifetime_destruct_dispose_and_adjusters() {
    auto make_hooks = [](LifetimeServiceObject*& singleton, LifetimeDestructSpy& spy) {
        LifetimeDestructHooks h{};
        h.singleton_slot = &singleton;
        h.wait_for_single_object = &spy_wait;
        h.reset_event = &spy_reset_event;
        h.set_event = &spy_set_event;
        h.close_handle = &spy_close_handle;
        h.destroy_embedded_member = &spy_destroy_member;
        h.destroy_narrow_range = &spy_destroy_narrow_range;
        h.delete_storage = &spy_delete_storage;
        h.delete_object = &spy_delete_object;
        h.user_data = &spy;
        return h;
    };

    // Full destruct with non-null string vector storage.
    {
        LifetimeServiceObject obj{};
        obj.strings = {0x1000u, 0x1048u, 0x1060u};
        obj.thread_handle = 0x1111u;
        obj.wake_event = 0x2222u;
        obj.idle_event = 0x3333u;
        obj.stop_flag = 0u;
        LifetimeServiceObject* singleton = &obj;
        LifetimeDestructSpy spy{};
        spy.obj = &obj;

        destruct_lifetime_service(obj, make_hooks(singleton, spy));

        assert(spy.event_count == 8);
        for (int i = 0; i < 8; ++i) {
            assert(spy.events[i] == i + 1);
        }
        assert(spy.destroy_range_calls == 1);
        assert(spy.destroyed_begin == 0x1000u && spy.destroyed_end == 0x1048u);
        assert(spy.delete_storage_calls == 1 && spy.deleted_storage_ptr == 0x1000u);
        assert(obj.strings.begin == 0u && obj.strings.end == 0u && obj.strings.capacity_end == 0u);
        assert(obj.primary_vtable == kLifetimeFinalBaseVtable);
        assert(obj.secondary16_vtable == kLifetimeBase16Vtable);
        assert(obj.secondary20_vtable == kLifetimeBase20Vtable);
        assert(obj.stop_flag == 1u);
        assert(singleton == nullptr);
    }

    // Destruct with strings.begin == 0 skips range destroy and preserves end/capacity_end.
    {
        LifetimeServiceObject obj{};
        obj.strings = {0u, 0xaaaa0001u, 0xaaaa0002u};
        obj.thread_handle = 0x10u;
        obj.wake_event = 0x20u;
        obj.idle_event = 0x30u;
        LifetimeServiceObject* singleton = &obj;
        LifetimeDestructSpy spy{};
        spy.obj = &obj;

        destruct_lifetime_service(obj, make_hooks(singleton, spy));

        assert(spy.event_count == 6);
        assert(spy.destroy_range_calls == 0);
        assert(spy.delete_storage_calls == 0);
        assert(obj.strings.end == 0xaaaa0001u);
        assert(obj.strings.capacity_end == 0xaaaa0002u);
        assert(singleton == nullptr);
    }

    // dispose_lifetime_service flag bit 0 controls deletion.
    {
        LifetimeServiceObject obj{};
        obj.thread_handle = 1u;
        obj.wake_event = 2u;
        obj.idle_event = 3u;
        LifetimeServiceObject* singleton = &obj;
        LifetimeDestructSpy spy{};
        spy.obj = &obj;

        assert(dispose_lifetime_service(nullptr, 1u, make_hooks(singleton, spy)) == nullptr);

        // flags = 2 (bit 0 clear) -> no delete_object call.
        LifetimeServiceObject* ret0 =
            dispose_lifetime_service(&obj, 2u, make_hooks(singleton, spy));
        assert(ret0 == &obj);
        assert(spy.delete_object_calls == 0);

        // flags = 3 (bit 0 set) -> calls delete_object(&obj).
        obj.stop_flag = 0u;
        spy = {};
        spy.obj = &obj;
        singleton = &obj;
        LifetimeServiceObject* ret1 =
            dispose_lifetime_service(&obj, 3u, make_hooks(singleton, spy));
        assert(ret1 == &obj);
        assert(spy.delete_object_calls == 1);
        assert(spy.deleted_object_ptr == &obj);
    }

    // Adjuster thunks (+0x10 and +0x14).
    {
        LifetimeServiceObject obj{};
        obj.thread_handle = 11u;
        obj.wake_event = 22u;
        obj.idle_event = 33u;
        LifetimeServiceObject* singleton = &obj;
        LifetimeDestructSpy spy{};
        spy.obj = &obj;

        assert(dispose_lifetime_service_from_secondary16(nullptr, 1u, make_hooks(singleton, spy)) ==
               nullptr);
        assert(dispose_lifetime_service_from_secondary20(nullptr, 1u, make_hooks(singleton, spy)) ==
               nullptr);

        void* sub16 = reinterpret_cast<std::uint8_t*>(&obj) + kLifetimeSecondary16Offset;
        LifetimeServiceObject* r16 =
            dispose_lifetime_service_from_secondary16(sub16, 1u, make_hooks(singleton, spy));
        assert(r16 == &obj);
        assert(spy.delete_object_calls == 1 && spy.deleted_object_ptr == &obj);
        assert(singleton == nullptr);

        obj.stop_flag = 0u;
        spy = {};
        spy.obj = &obj;
        singleton = &obj;
        void* sub20 = reinterpret_cast<std::uint8_t*>(&obj) + kLifetimeSecondary20Offset;
        LifetimeServiceObject* r20 =
            dispose_lifetime_service_from_secondary20(sub20, 0u, make_hooks(singleton, spy));
        assert(r20 == &obj);
        assert(spy.delete_object_calls == 0);
        assert(singleton == nullptr);
    }
}

struct LifetimeSingletonSpy {
    alignas(16) std::uint8_t storage[kLifetimeObjectSize]{};
    int alloc_calls = 0;
    std::size_t last_alloc_bytes = 0;
    bool fail_alloc = false;
    int ctor_calls = 0;
    LifetimeServiceObject* ctor_arg = nullptr;
};

void* spy_lifetime_alloc(std::size_t bytes, void* user_data) {
    auto* spy = static_cast<LifetimeSingletonSpy*>(user_data);
    ++spy->alloc_calls;
    spy->last_alloc_bytes = bytes;
    return spy->fail_alloc ? nullptr : static_cast<void*>(spy->storage);
}

LifetimeServiceObject* spy_lifetime_ctor(LifetimeServiceObject* obj, void* user_data) {
    auto* spy = static_cast<LifetimeSingletonSpy*>(user_data);
    ++spy->ctor_calls;
    spy->ctor_arg = obj;
    obj->primary_vtable = kLifetimePrimaryVtable;
    obj->config_value_24 = 0x15u;
    return obj;
}

void test_lifetime_singleton_and_secondary_offsets() {
    // ensure_lifetime_service_singleton (VA 0x44ebe0).
    {
        LifetimeSingletonSpy spy{};
        LifetimeServiceObject* slot = nullptr;
        LifetimeSingletonHooks hooks{&slot, &spy_lifetime_alloc, &spy_lifetime_ctor, &spy};

        // Null slot -> no alloc.
        assert(ensure_lifetime_service_singleton(
                   LifetimeSingletonHooks{nullptr, &spy_lifetime_alloc, &spy_lifetime_ctor, &spy}) ==
               nullptr);
        assert(spy.alloc_calls == 0);

        // Alloc failure -> slot = nullptr, no ctor.
        spy.fail_alloc = true;
        assert(ensure_lifetime_service_singleton(hooks) == nullptr);
        assert(slot == nullptr);
        assert(spy.alloc_calls == 1 && spy.last_alloc_bytes == kLifetimeObjectSize);
        assert(spy.ctor_calls == 0);

        // Alloc success -> constructs and caches singleton.
        spy.fail_alloc = false;
        LifetimeServiceObject* created = ensure_lifetime_service_singleton(hooks);
        assert(created == reinterpret_cast<LifetimeServiceObject*>(spy.storage));
        assert(slot == created);
        assert(spy.alloc_calls == 2 && spy.ctor_calls == 1 && spy.ctor_arg == created);
        assert(created->primary_vtable == kLifetimePrimaryVtable);
        assert(created->config_value_24 == 0x15u);

        // Already initialized -> short-circuits without allocating or constructing.
        assert(ensure_lifetime_service_singleton(hooks) == created);
        assert(spy.alloc_calls == 2 && spy.ctor_calls == 1);
    }

    // Secondary interface offset getters (VAs 0x44f0c0, 0x44f0d0).
    {
        LifetimeServiceObject obj{};
        const LifetimeServiceObject& cobj = obj;
        const auto* base = reinterpret_cast<const std::uint8_t*>(&obj);

        assert(get_secondary_interface_offset_16c(static_cast<LifetimeServiceObject*>(nullptr)) ==
               nullptr);
        assert(get_secondary_interface_offset_16c(
                   static_cast<const LifetimeServiceObject*>(nullptr)) == nullptr);
        assert(get_secondary_interface_offset_26c(static_cast<LifetimeServiceObject*>(nullptr)) ==
               nullptr);
        assert(get_secondary_interface_offset_26c(
                   static_cast<const LifetimeServiceObject*>(nullptr)) == nullptr);

        assert(get_secondary_interface_offset_16c(&obj) == base + 0x16cu);
        assert(get_secondary_interface_offset_16c(&cobj) == base + 0x16cu);
        assert(get_secondary_interface_offset_26c(&obj) == base + 0x26cu);
        assert(get_secondary_interface_offset_26c(&cobj) == base + 0x26cu);
    }
}

struct HttpBuildSpy {
    std::vector<std::string> sends;
    std::vector<const void*> raw_ptrs;
    std::vector<std::uint32_t> raw_sizes;
    int fail_on_call = -1; // 0-based call index to fail
    std::uint32_t last_error = 10054u;
    int last_error_calls = 0;
};

bool spy_http_send(const void* data, std::uint32_t size, void* user_data) {
    auto* spy = static_cast<HttpBuildSpy*>(user_data);
    const int idx = static_cast<int>(spy->sends.size());
    spy->raw_ptrs.push_back(data);
    spy->raw_sizes.push_back(size);
    if (data != nullptr && size > 0u) {
        spy->sends.emplace_back(static_cast<const char*>(data), size);
    } else {
        spy->sends.emplace_back();
    }
    return idx != spy->fail_on_call;
}

std::uint32_t spy_http_build_last_error(void* user_data) {
    auto* spy = static_cast<HttpBuildSpy*>(user_data);
    ++spy->last_error_calls;
    return spy->last_error;
}

void test_http_request_build() {
    // GET success.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingSend;
        conn.request_method = kHttpMethodGet;
        conn.path = "/songs/leaderboard?id=42";
        conn.host = "api.riffracer.example";
        conn.extra_headers = "X-Game: RiffRacer\r\n";
        conn.flag_d0 = 0u;
        conn.error_code_d4 = 0x1234u;

        HttpBuildSpy spy{};
        HttpRequestBuildHooks hooks{};
        hooks.socket_send = &spy_http_send;
        hooks.socket_get_last_error = &spy_http_build_last_error;
        hooks.user_data = &spy;

        build_and_send_http_request(conn, hooks);
        assert(conn.state_64 == kHttpStatePendingResponse);
        assert(conn.flag_d0 == 0u);
        assert(conn.error_code_d4 == 0x1234u);
        assert(spy.sends.size() == 1u);
        assert(spy.last_error_calls == 0);
        const std::string expected =
            "GET /songs/leaderboard?id=42 HTTP/1.1\r\n"
            "Host: api.riffracer.example\r\n"
            "Connection: Close\r\n"
            "User-Agent: OctaneHTTP/5.1\r\n"
            "X-Game: RiffRacer\r\n"
            "\r\n";
        assert(spy.sends[0] == expected);
    }

    // GET send failure resets buffer, flag_d0, error_code_d4, state_64.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingSend;
        conn.request_method = kHttpMethodGet;
        conn.path = "/fail";
        conn.host = "example.org";
        conn.response_buffer = {'o', 'l', 'd'};
        const std::size_t cap_before = conn.response_buffer.capacity();

        HttpBuildSpy spy{};
        spy.fail_on_call = 0;
        spy.last_error = 10053u;
        HttpRequestBuildHooks hooks{};
        hooks.socket_send = &spy_http_send;
        hooks.socket_get_last_error = &spy_http_build_last_error;
        hooks.user_data = &spy;

        build_and_send_http_request(conn, hooks);
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
        assert(conn.error_code_d4 == 10053u);
        assert(conn.response_buffer.empty());
        assert(conn.response_buffer.capacity() == cap_before);
        assert(spy.last_error_calls == 1);
    }

    // POST success (header + body).
    {
        const char body[] = "{\"score\":9999}";
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingSend;
        conn.request_method = kHttpMethodPost;
        conn.path = "/submit";
        conn.host = "scores.example";
        conn.extra_headers = "Content-Type: application/json\r\n";
        conn.post_body = body;
        conn.post_body_size = static_cast<std::uint32_t>(sizeof(body) - 1u);

        HttpBuildSpy spy{};
        HttpRequestBuildHooks hooks{};
        hooks.socket_send = &spy_http_send;
        hooks.socket_get_last_error = &spy_http_build_last_error;
        hooks.user_data = &spy;

        build_and_send_http_request(conn, hooks);
        assert(conn.state_64 == kHttpStatePendingResponse);
        assert(spy.sends.size() == 2u);
        const std::string expected_hdr =
            "POST /submit HTTP/1.1\r\n"
            "Host: scores.example\r\n"
            "Connection: Close\r\n"
            "User-Agent: OctaneHTTP/5.1\r\n"
            "Content-Length: 14\r\n"
            "Content-Type: application/json\r\n"
            "\r\n";
        assert(spy.sends[0] == expected_hdr);
        assert(spy.raw_ptrs[1] == body);
        assert(spy.raw_sizes[1] == 14u);
        assert(spy.sends[1] == "{\"score\":9999}");
        assert(spy.last_error_calls == 0);
    }

    // POST with 0-byte body still invokes second socket_send with (post_body, 0).
    {
        HttpClientConnection conn{};
        conn.request_method = kHttpMethodPost;
        conn.path = "/empty";
        conn.host = "scores.example";
        conn.post_body = nullptr;
        conn.post_body_size = 0u;

        HttpBuildSpy spy{};
        HttpRequestBuildHooks hooks{};
        hooks.socket_send = &spy_http_send;
        hooks.socket_get_last_error = &spy_http_build_last_error;
        hooks.user_data = &spy;

        build_and_send_http_request(conn, hooks);
        assert(conn.state_64 == kHttpStatePendingResponse);
        assert(spy.sends.size() == 2u);
        assert(spy.raw_sizes[1] == 0u);
    }

    // POST header send failure does NOT call body send.
    {
        const char body[] = "abc";
        HttpClientConnection conn{};
        conn.request_method = kHttpMethodPost;
        conn.path = "/p";
        conn.host = "h";
        conn.post_body = body;
        conn.post_body_size = 3u;
        conn.response_buffer = {1u, 2u};

        HttpBuildSpy spy{};
        spy.fail_on_call = 0;
        spy.last_error = 42u;
        HttpRequestBuildHooks hooks{};
        hooks.socket_send = &spy_http_send;
        hooks.socket_get_last_error = &spy_http_build_last_error;
        hooks.user_data = &spy;

        build_and_send_http_request(conn, hooks);
        assert(spy.sends.size() == 1u);
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
        assert(conn.error_code_d4 == 42u);
        assert(conn.response_buffer.empty());
    }

    // POST body send failure resets connection after header succeeded.
    {
        const char body[] = "payload";
        HttpClientConnection conn{};
        conn.request_method = kHttpMethodPost;
        conn.path = "/p";
        conn.host = "h";
        conn.post_body = body;
        conn.post_body_size = 7u;

        HttpBuildSpy spy{};
        spy.fail_on_call = 1;
        spy.last_error = 77u;
        HttpRequestBuildHooks hooks{};
        hooks.socket_send = &spy_http_send;
        hooks.socket_get_last_error = &spy_http_build_last_error;
        hooks.user_data = &spy;

        build_and_send_http_request(conn, hooks);
        assert(spy.sends.size() == 2u);
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
        assert(conn.error_code_d4 == 77u);
    }

    // Unknown method (>1) skips send and sets state_64 = 2.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingSend;
        conn.request_method = 99u;
        conn.flag_d0 = 0u;
        conn.error_code_d4 = 0x5555u;

        HttpBuildSpy spy{};
        HttpRequestBuildHooks hooks{};
        hooks.socket_send = &spy_http_send;
        hooks.socket_get_last_error = &spy_http_build_last_error;
        hooks.user_data = &spy;

        build_and_send_http_request(conn, hooks);
        assert(spy.sends.empty());
        assert(spy.last_error_calls == 0);
        assert(conn.state_64 == kHttpStatePendingResponse);
        assert(conn.flag_d0 == 0u);
        assert(conn.error_code_d4 == 0x5555u);
    }
}

struct HttpParseSpy {
    std::string payload;
    std::uint32_t available_override = 0u;
    bool use_available_override = false;
    bool has_location = false;
    std::string location_value;
    std::string requested_header;
    int get_header_calls = 0;
    bool connect_ok = true;
    int connect_calls = 0;
    std::string connected_host;
    std::uint32_t connected_port = 0u;
    std::uint32_t last_error = 10061u;
    int last_error_calls = 0;
    std::uint32_t received_max_bytes = 0u;
};

std::uint32_t spy_http_available(void* user_data) {
    auto* spy = static_cast<HttpParseSpy*>(user_data);
    return spy->use_available_override
               ? spy->available_override
               : static_cast<std::uint32_t>(spy->payload.size());
}

void spy_http_receive(std::vector<std::uint8_t>& buffer,
                      std::uint32_t max_bytes,
                      void* user_data) {
    auto* spy = static_cast<HttpParseSpy*>(user_data);
    spy->received_max_bytes = max_bytes;
    const std::size_t n =
        (spy->payload.size() < max_bytes) ? spy->payload.size() : static_cast<std::size_t>(max_bytes);
    buffer.insert(buffer.end(),
                  reinterpret_cast<const std::uint8_t*>(spy->payload.data()),
                  reinterpret_cast<const std::uint8_t*>(spy->payload.data()) + n);
}

bool spy_http_get_header(const char* name, std::string& out_value, void* user_data) {
    auto* spy = static_cast<HttpParseSpy*>(user_data);
    ++spy->get_header_calls;
    spy->requested_header = (name != nullptr) ? name : "";
    if (!spy->has_location) {
        return false;
    }
    out_value = spy->location_value;
    return true;
}

bool spy_http_connect(const char* host, std::uint32_t port, void* user_data) {
    auto* spy = static_cast<HttpParseSpy*>(user_data);
    ++spy->connect_calls;
    spy->connected_host = (host != nullptr) ? host : "";
    spy->connected_port = port;
    return spy->connect_ok;
}

std::uint32_t spy_http_parse_last_error(void* user_data) {
    auto* spy = static_cast<HttpParseSpy*>(user_data);
    ++spy->last_error_calls;
    return spy->last_error;
}

HttpResponseParseHooks make_parse_hooks(HttpParseSpy& spy) {
    HttpResponseParseHooks h{};
    h.socket_available = &spy_http_available;
    h.socket_receive = &spy_http_receive;
    h.get_header = &spy_http_get_header;
    h.socket_connect = &spy_http_connect;
    h.socket_get_last_error = &spy_http_parse_last_error;
    h.user_data = &spy;
    return h;
}

void test_http_response_parse() {
    // 200 OK with body and case-insensitive protocol prefix.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingResponse;
        conn.redirect_limit = 3u;
        conn.error_code_d4 = 0x1111u;

        HttpParseSpy spy{};
        spy.payload = "http/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\nhello world";

        parse_http_response(conn, make_parse_hooks(spy));
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
        assert(conn.status_code_d8 == 200u);
        assert(conn.error_code_d4 == 0x1111u);
        assert(conn.has_body);
        assert(conn.response_buffer.back() == 0u);
        assert(std::strcmp(
                   reinterpret_cast<const char*>(conn.response_buffer.data() + conn.body_offset),
                   "hello world") == 0);
        assert(spy.get_header_calls == 0);
        assert(spy.connect_calls == 0);
    }

    // Empty receive -> parse error 0xffffffff.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingResponse;
        HttpParseSpy spy{};
        spy.payload = "";
        parse_http_response(conn, make_parse_hooks(spy));
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
        assert(conn.error_code_d4 == kHttpParseErrorCode);
        assert(conn.response_buffer.empty());
    }

    // Missing "\r\n\r\n" -> has_body false, parse error.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingResponse;
        HttpParseSpy spy{};
        spy.payload = "HTTP/1.1 200 OK\r\nNo-Blank-Line";
        parse_http_response(conn, make_parse_hooks(spy));
        assert(!conn.has_body);
        assert(conn.body_offset == 0u);
        assert(conn.error_code_d4 == kHttpParseErrorCode);
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
        assert(conn.response_buffer.empty());
    }

    // Malformed status lines: wrong prefix, missing space, boundary <=4, non-digits.
    {
        const char* bad_responses[] = {
            "FTP/1.1 200 OK\r\n\r\n",
            "HTTP/1.1\r\n\r\n",
            "HTTP/1.1 200\r\n\r\n", // first_crlf - first_space == 4 -> rejected by jae
            "HTTP/1.1 20A OK\r\n\r\n",
            "HTTP/1.1 /00 OK\r\n\r\n",
            "HTTP/1.1 2:0 OK\r\n\r\n",
        };
        for (const char* resp : bad_responses) {
            HttpClientConnection conn{};
            conn.state_64 = kHttpStatePendingResponse;
            HttpParseSpy spy{};
            spy.payload = resp;
            parse_http_response(conn, make_parse_hooks(spy));
            assert(conn.error_code_d4 == kHttpParseErrorCode);
            assert(conn.state_64 == kHttpStateIdle);
            assert(conn.flag_d0 == 1u);
            assert(conn.response_buffer.empty());
        }
    }

    // Boundary acceptance: "HTTP/1.1 204 \r\n\r\n" has first_crlf - first_space == 5 (>4).
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingResponse;
        HttpParseSpy spy{};
        spy.payload = "HTTP/1.1 204 \r\n\r\n";
        parse_http_response(conn, make_parse_hooks(spy));
        assert(conn.status_code_d8 == 204u);
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
    }

    // 302 with redirect_limit == 0 stores status_code_d8 without redirecting.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingResponse;
        conn.redirect_limit = 0u;
        HttpParseSpy spy{};
        spy.payload = "HTTP/1.1 302 Found\r\nLocation: http://other.example/x\r\n\r\n";
        spy.has_location = true;
        spy.location_value = "http://other.example/x";
        parse_http_response(conn, make_parse_hooks(spy));
        assert(conn.status_code_d8 == 302u);
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);
        assert(spy.get_header_calls == 0);
        assert(spy.connect_calls == 0);
    }

    // 301 redirect with default port 80 and path split.
    {
        HttpClientConnection conn{};
        conn.state_64 = kHttpStatePendingResponse;
        conn.redirect_limit = 2u;
        HttpParseSpy spy{};
        spy.payload = "HTTP/1.1 301 Moved\r\nLocation: HTTP://cdn.example.org/tracks/1.dat\r\n\r\n";
        spy.has_location = true;
        spy.location_value = "HTTP://cdn.example.org/tracks/1.dat";
        parse_http_response(conn, make_parse_hooks(spy));
        assert(spy.requested_header == "Location");
        assert(conn.host == "cdn.example.org");
        assert(conn.path == "/tracks/1.dat");
        assert(conn.redirect_limit == 1u);
        assert(spy.connect_calls == 1);
        assert(spy.connected_host == "cdn.example.org");
        assert(spy.connected_port == 80u);
        assert(conn.flag_d0 == 0u);
        assert(conn.state_64 == kHttpStatePendingSend);
    }

    // 302 redirect without trailing slash sets path = "/" and explicit port 8080.
    {
        HttpClientConnection conn{};
        conn.redirect_limit = 1u;
        HttpParseSpy spy{};
        spy.payload = "HTTP/1.1 302 Found\r\n\r\n";
        spy.has_location = true;
        spy.location_value = "http://alt.example:8080";
        parse_http_response(conn, make_parse_hooks(spy));
        assert(conn.host == "alt.example");
        assert(conn.path == "/");
        assert(conn.redirect_limit == 0u);
        assert(spy.connected_host == "alt.example");
        assert(spy.connected_port == 8080u);
        assert(conn.flag_d0 == 0u);
        assert(conn.state_64 == kHttpStatePendingSend);
    }

    // Port boundary tests: 1 and 65534 accepted; 0 and 65535 rejected.
    {
        const std::pair<const char*, std::uint32_t> valid_ports[] = {
            {"http://h:1/a", 1u},
            {"http://h:65534/b", 65534u},
        };
        for (const auto& tc : valid_ports) {
            HttpClientConnection conn{};
            conn.redirect_limit = 1u;
            HttpParseSpy spy{};
            spy.payload = "HTTP/1.1 307 Temp\r\n\r\n";
            spy.has_location = true;
            spy.location_value = tc.first;
            parse_http_response(conn, make_parse_hooks(spy));
            assert(spy.connect_calls == 1);
            assert(spy.connected_port == tc.second);
            assert(conn.state_64 == kHttpStatePendingSend);
        }

        const char* invalid_locations[] = {
            "https://secure.example/x", // non-http scheme
            "http://h:0/a",
            "http://h:65535/a",
            "http://h:-5/a",
            "http://h:notaport/a",
        };
        for (const char* loc : invalid_locations) {
            HttpClientConnection conn{};
            conn.redirect_limit = 2u;
            HttpParseSpy spy{};
            spy.payload = "HTTP/1.1 302 Found\r\n\r\n";
            spy.has_location = true;
            spy.location_value = loc;
            parse_http_response(conn, make_parse_hooks(spy));
            assert(spy.connect_calls == 0);
            assert(conn.redirect_limit == 2u);
            assert(conn.error_code_d4 == kHttpParseErrorCode);
            assert(conn.state_64 == kHttpStateIdle);
            assert(conn.flag_d0 == 1u);
            assert(conn.response_buffer.empty());
        }
    }

    // Redirect missing Location header or connect failure.
    {
        HttpClientConnection conn{};
        conn.redirect_limit = 1u;
        HttpParseSpy spy{};
        spy.payload = "HTTP/1.1 302 Found\r\n\r\n";
        spy.has_location = false;
        parse_http_response(conn, make_parse_hooks(spy));
        assert(conn.error_code_d4 == kHttpParseErrorCode);
        assert(conn.state_64 == kHttpStateIdle);
        assert(conn.flag_d0 == 1u);

        HttpClientConnection conn2{};
        conn2.redirect_limit = 2u;
        HttpParseSpy spy2{};
        spy2.payload = "HTTP/1.1 302 Found\r\n\r\n";
        spy2.has_location = true;
        spy2.location_value = "http://down.example/z";
        spy2.connect_ok = false;
        spy2.last_error = 10060u;
        parse_http_response(conn2, make_parse_hooks(spy2));
        assert(conn2.redirect_limit == 1u);
        assert(spy2.last_error_calls == 1);
        assert(conn2.error_code_d4 == 10060u);
        assert(conn2.state_64 == kHttpStateIdle);
        assert(conn2.flag_d0 == 1u);
        assert(conn2.response_buffer.empty());
    }
}

std::uint16_t read_utf16le_unit(const std::uint8_t* src, std::size_t index) {
    return static_cast<std::uint16_t>(src[index * 2u]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(src[index * 2u + 1u]) << 8u);
}

std::string read_ascii_utf16le(const std::uint8_t* src, std::size_t max_units) {
    std::string out;
    for (std::size_t i = 0u; i < max_units; ++i) {
        const std::uint16_t u = read_utf16le_unit(src, i);
        if (u == 0u) {
            break;
        }
        out.push_back(static_cast<char>(u & 0xffu));
    }
    return out;
}

struct LifetimeCtorSpy {
    int embedded_ctor_calls = 0;
    void* embedded_ptr = nullptr;
    int get_user_calls = 0;
    std::uint32_t user_formats[4]{};
    int user_mode = 0; // 0=display ok, 1=MORE_DATA then ok, 2=fail->SAM ok, 3=all fail, 4=MORE_DATA then fail
    std::string display_name = "Alice";
    std::string sam_name = "DOMAIN\\alice";
    std::uint32_t more_data_len = 80u;
    std::uint32_t last_error = 5u;
    int alloc_calls = 0;
    std::size_t last_alloc_bytes = 0u;
    int free_calls = 0;
    void* allocated_ptr = nullptr;
    std::uint16_t lang_id = 0x0409u;
    int read_config_calls = 0;
    bool mutate_priority_in_config = false;
    std::uint32_t mutated_priority = 1u;
    int create_event_calls = 0;
    std::int32_t event_manual[2]{};
    std::int32_t event_initial[2]{};
    int begin_thread_calls = 0;
    std::uint32_t thread_start_va = 0u;
    void* thread_arglist = nullptr;
    std::uint32_t returned_thread_handle = 0x7777u;
    std::uint32_t returned_thread_id = 0x9001u;
    int set_priority_calls = 0;
    std::uint32_t set_priority_handle = 0u;
    std::int32_t set_priority_value = 999;
};

void spy_ctor_embedded(void* ptr, void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    ++spy->embedded_ctor_calls;
    spy->embedded_ptr = ptr;
}

bool spy_get_user_name_ex_w(std::uint32_t format,
                            std::uint16_t* buffer,
                            std::uint32_t* size_inout,
                            void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    if (spy->get_user_calls < 4) {
        spy->user_formats[spy->get_user_calls] = format;
    }
    const int call = spy->get_user_calls++;
    auto write_str = [](std::uint16_t* dst, const std::string& s, std::uint32_t* len_out) {
        for (std::size_t i = 0u; i < s.size(); ++i) {
            dst[i] = static_cast<std::uint16_t>(static_cast<unsigned char>(s[i]));
        }
        dst[s.size()] = 0u;
        *len_out = static_cast<std::uint32_t>(s.size());
    };

    if (spy->user_mode == 0) {
        write_str(buffer, spy->display_name, size_inout);
        return true;
    }
    if (spy->user_mode == 1) {
        if (call == 0) {
            *size_inout = spy->more_data_len;
            return false;
        }
        write_str(buffer, spy->display_name, size_inout);
        return true;
    }
    if (spy->user_mode == 2) {
        if (call == 0) {
            return false;
        }
        write_str(buffer, spy->sam_name, size_inout);
        return true;
    }
    if (spy->user_mode == 4) {
        if (call == 0) {
            *size_inout = spy->more_data_len;
            return false;
        }
        return false;
    }
    return false;
}

std::uint32_t spy_ctor_get_last_error(void* user_data) {
    return static_cast<LifetimeCtorSpy*>(user_data)->last_error;
}

void* spy_ctor_alloc_array(std::size_t bytes, void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    ++spy->alloc_calls;
    spy->last_alloc_bytes = bytes;
    spy->allocated_ptr = ::new std::uint8_t[bytes]();
    return spy->allocated_ptr;
}

void spy_ctor_free_array(void* ptr, void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    ++spy->free_calls;
    assert(ptr == spy->allocated_ptr);
    ::delete[] static_cast<std::uint8_t*>(ptr);
    spy->allocated_ptr = nullptr;
}

std::uint16_t spy_ctor_get_lang_id(void* user_data) {
    return static_cast<LifetimeCtorSpy*>(user_data)->lang_id;
}

void spy_ctor_read_config(LifetimeServiceObject& obj, void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    ++spy->read_config_calls;
    if (spy->mutate_priority_in_config) {
        obj.thread_priority = spy->mutated_priority;
    }
}

std::uint32_t spy_ctor_create_event(std::uint32_t security_attrs,
                                    std::int32_t manual_reset,
                                    std::int32_t initial_state,
                                    const char* name,
                                    void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    assert(security_attrs == 0u);
    assert(name == nullptr);
    const int idx = spy->create_event_calls++;
    assert(idx < 2);
    spy->event_manual[idx] = manual_reset;
    spy->event_initial[idx] = initial_state;
    return (idx == 0) ? 0x1010u : 0x2020u;
}

std::uint32_t spy_ctor_begin_thread(std::uint32_t security,
                                    std::uint32_t stack_size,
                                    std::uint32_t start_address,
                                    void* arglist,
                                    std::uint32_t initflag,
                                    std::uint32_t* out_thread_id,
                                    void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    assert(security == 0u && stack_size == 0u && initflag == 0u);
    ++spy->begin_thread_calls;
    spy->thread_start_va = start_address;
    spy->thread_arglist = arglist;
    if (out_thread_id != nullptr) {
        *out_thread_id = spy->returned_thread_id;
    }
    return spy->returned_thread_handle;
}

std::int32_t spy_ctor_set_priority(std::uint32_t handle,
                                   std::int32_t priority,
                                   void* user_data) {
    auto* spy = static_cast<LifetimeCtorSpy*>(user_data);
    ++spy->set_priority_calls;
    spy->set_priority_handle = handle;
    spy->set_priority_value = priority;
    return 1;
}

LifetimeConstructHooks make_ctor_hooks(LifetimeServiceObject*& singleton, LifetimeCtorSpy& spy) {
    LifetimeConstructHooks h{};
    h.singleton_slot = &singleton;
    h.construct_embedded_member = &spy_ctor_embedded;
    h.get_user_name_ex_w = &spy_get_user_name_ex_w;
    h.get_last_error = &spy_ctor_get_last_error;
    h.alloc_array = &spy_ctor_alloc_array;
    h.free_array = &spy_ctor_free_array;
    h.get_user_default_lang_id = &spy_ctor_get_lang_id;
    h.read_config = &spy_ctor_read_config;
    h.create_event = &spy_ctor_create_event;
    h.begin_thread_ex = &spy_ctor_begin_thread;
    h.set_thread_priority = &spy_ctor_set_priority;
    h.user_data = &spy;
    return h;
}

void test_lifetime_construct() {
    // Null object returns nullptr.
    assert(construct_lifetime_service(nullptr) == nullptr);

    // Direct NameDisplay success, events, thread spawn, priority 1 -> 0.
    {
        LifetimeServiceObject obj{};
        LifetimeServiceObject* singleton = nullptr;
        LifetimeCtorSpy spy{};
        spy.user_mode = 0;
        spy.display_name = "RiffPlayer";
        spy.lang_id = 0x040cu; // French (primary 0x0c -> 1)

        LifetimeServiceObject* ret =
            construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
        assert(ret == &obj);
        assert(singleton == &obj);
        assert(obj.primary_vtable == kLifetimePrimaryVtable);
        assert(obj.secondary16_vtable == kLifetimeSecondary16Vtable);
        assert(obj.secondary20_vtable == kLifetimeSecondary20Vtable);
        assert(obj.strings.begin == 0u && obj.strings.end == 0u && obj.strings.capacity_end == 0u);
        assert(obj.field_2c == kLifetimeDefaultField2c);
        assert(obj.field_384 == 0u && obj.field_388 == 0u && obj.stop_flag == 0u);
        assert(spy.embedded_ctor_calls == 1 && spy.embedded_ptr == obj.embedded_member_130);
        assert(spy.get_user_calls == 1 && spy.user_formats[0] == kLifetimeNameDisplay);
        assert(read_ascii_utf16le(obj.user_name_buffers, 64u) == "RiffPlayer");
        assert(read_ascii_utf16le(obj.user_name_buffers + 0x80u, 64u) == "RiffPlayer");
        assert(obj.config_value_24 == 1u);
        assert(obj.config_flag_28 == 0u && obj.config_flag_29 == 0u);
        assert(spy.read_config_calls == 1);
        assert(spy.create_event_calls == 2);
        assert(spy.event_manual[0] == 0 && spy.event_initial[0] == 0);
        assert(spy.event_manual[1] == 1 && spy.event_initial[1] == 1);
        assert(obj.wake_event == 0x1010u && obj.idle_event == 0x2020u);
        assert(spy.begin_thread_calls == 1);
        assert(spy.thread_start_va == kLifetimeThreadDispatchVa);
        assert(spy.thread_arglist == &obj.secondary20_vtable);
        assert(obj.thread_handle == 0x7777u && obj.thread_id == 0x9001u);
        assert(spy.set_priority_calls == 1);
        assert(spy.set_priority_handle == 0x7777u && spy.set_priority_value == 0);
    }

    // ERROR_MORE_DATA heap retry with >63-char name truncates to 63 chars + NUL in both buffers.
    {
        LifetimeServiceObject obj{};
        LifetimeServiceObject* singleton = nullptr;
        LifetimeCtorSpy spy{};
        spy.user_mode = 1;
        spy.last_error = kLifetimeErrorMoreData;
        spy.more_data_len = 80u;
        spy.display_name = std::string(72u, 'Z');

        construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
        assert(spy.get_user_calls == 2);
        assert(spy.user_formats[0] == kLifetimeNameDisplay);
        assert(spy.user_formats[1] == kLifetimeNameDisplay);
        assert(spy.alloc_calls == 1 && spy.last_alloc_bytes == 160u);
        assert(spy.free_calls == 1);
        assert(read_ascii_utf16le(obj.user_name_buffers, 64u) == std::string(63u, 'Z'));
        assert(read_utf16le_unit(obj.user_name_buffers, 63u) == 0u);
        assert(read_ascii_utf16le(obj.user_name_buffers + 0x80u, 64u) == std::string(63u, 'Z'));
        assert(read_utf16le_unit(obj.user_name_buffers + 0x80u, 63u) == 0u);
    }

    // Non-MORE_DATA error falls back to NameSamCompatible (2); if that fails, "Username".
    {
        LifetimeServiceObject obj{};
        LifetimeServiceObject* singleton = nullptr;
        LifetimeCtorSpy spy{};
        spy.user_mode = 2;
        spy.last_error = 1332u;
        spy.sam_name = "PC\\racer";
        construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
        assert(spy.get_user_calls == 2);
        assert(spy.user_formats[0] == kLifetimeNameDisplay);
        assert(spy.user_formats[1] == kLifetimeNameSamCompatible);
        assert(read_ascii_utf16le(obj.user_name_buffers, 64u) == "PC\\racer");
        assert(read_ascii_utf16le(obj.user_name_buffers + 0x80u, 64u) == "PC\\racer");

        LifetimeServiceObject obj2{};
        LifetimeCtorSpy spy2{};
        spy2.user_mode = 3;
        spy2.last_error = 5u;
        construct_lifetime_service(&obj2, make_ctor_hooks(singleton, spy2));
        assert(read_ascii_utf16le(obj2.user_name_buffers, 64u) == "Username");
        assert(read_ascii_utf16le(obj2.user_name_buffers + 0x80u, 64u) == "Username");
    }

    // Complete verification of all 32 primary language IDs (0x00..0x1f) + out-of-range (0x20)
    // and Chinese Traditional vs Simplified.
    {
        const std::uint32_t expected_for_sublang_0[33] = {
            0x00u, // 0x00 neutral -> default 0
            0x13u, // 0x01 Arabic -> 19
            0x00u, // 0x02 Bulgarian -> 0
            0x00u, // 0x03 Catalan -> 0
            0x07u, // 0x04 Chinese (sublang 0 != 1 -> 7)
            0x00u, // 0x05 Czech -> 0
            0x0fu, // 0x06 Danish -> 15
            0x02u, // 0x07 German -> 2
            0x00u, // 0x08 Greek -> 0
            0x00u, // 0x09 English -> 0
            0x04u, // 0x0a Spanish -> 4
            0x10u, // 0x0b Finnish -> 16
            0x01u, // 0x0c French -> 1
            0x00u, // 0x0d Hebrew -> 0
            0x00u, // 0x0e Hungarian -> 0
            0x00u, // 0x0f Icelandic -> 0
            0x03u, // 0x10 Italian -> 3
            0x05u, // 0x11 Japanese -> 5
            0x09u, // 0x12 Korean -> 9
            0x06u, // 0x13 Dutch -> 6
            0x12u, // 0x14 Norwegian -> 18
            0x0du, // 0x15 Polish -> 13
            0x0au, // 0x16 Portuguese -> 10
            0x00u, // 0x17 Romansh -> 0
            0x00u, // 0x18 Romanian -> 0
            0x0bu, // 0x19 Russian -> 11
            0x00u, // 0x1a Croatian -> 0
            0x00u, // 0x1b Slovak -> 0
            0x00u, // 0x1c Albanian -> 0
            0x0eu, // 0x1d Swedish -> 14
            0x00u, // 0x1e Thai -> 0
            0x11u, // 0x1f Turkish -> 17
            0x00u, // 0x20 Urdu (> 0x1f) -> 0
        };
        for (std::uint16_t primary = 0u; primary <= 0x20u; ++primary) {
            LifetimeServiceObject obj{};
            LifetimeServiceObject* singleton = nullptr;
            LifetimeCtorSpy spy{};
            spy.lang_id = primary;
            construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
            assert(obj.config_value_24 == expected_for_sublang_0[primary]);
        }

        // Chinese Traditional (sublang 1 -> 0x0404) yields 8; Simplified (sublang 2 -> 0x0804) yields 7.
        {
            LifetimeServiceObject obj_trad{};
            LifetimeServiceObject obj_simp{};
            LifetimeServiceObject* singleton = nullptr;
            LifetimeCtorSpy spy_trad{};
            spy_trad.lang_id = 0x0404u;
            construct_lifetime_service(&obj_trad, make_ctor_hooks(singleton, spy_trad));
            assert(obj_trad.config_value_24 == 8u);

            LifetimeCtorSpy spy_simp{};
            spy_simp.lang_id = 0x0804u;
            construct_lifetime_service(&obj_simp, make_ctor_hooks(singleton, spy_simp));
            assert(obj_simp.config_value_24 == 7u);
        }
    }

    // Regional flags: config_flag_28 (English sublangs 2,3,5,6) and config_flag_29 (ES/PT).
    {
        for (std::uint16_t sub = 0u; sub <= 8u; ++sub) {
            LifetimeServiceObject obj{};
            LifetimeServiceObject* singleton = nullptr;
            LifetimeCtorSpy spy{};
            spy.lang_id = static_cast<std::uint16_t>((sub << 10u) | 0x09u);
            construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
            const bool expect_28 = (sub == 2u || sub == 3u || sub == 5u || sub == 6u);
            assert(obj.config_flag_28 == (expect_28 ? 1u : 0u));
            assert(obj.config_flag_29 == 0u);
        }

        for (std::uint16_t primary : {std::uint16_t{0x0au}, std::uint16_t{0x16u}}) {
            for (std::uint16_t sub = 0u; sub <= 0x17u; ++sub) {
                LifetimeServiceObject obj{};
                LifetimeServiceObject* singleton = nullptr;
                LifetimeCtorSpy spy{};
                spy.lang_id = static_cast<std::uint16_t>((sub << 10u) | primary);
                construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
                const bool expect_29 =
                    (sub >= 1u && sub <= 0x15u && sub != 0x03u && sub != 0x14u);
                assert(obj.config_flag_29 == (expect_29 ? 1u : 0u));
                assert(obj.config_flag_28 == 0u);
            }
        }
    }

    // Thread priority mapping (0 -> -1, 1 -> 0, 2 -> +1, other -> 0) and invalid thread handle.
    {
        const std::pair<std::uint32_t, std::int32_t> prio_cases[] = {
            {0u, -1},
            {1u, 0},
            {2u, 1},
            {5u, 0},
        };
        for (const auto& tc : prio_cases) {
            LifetimeServiceObject obj{};
            LifetimeServiceObject* singleton = nullptr;
            LifetimeCtorSpy spy{};
            spy.mutate_priority_in_config = true;
            spy.mutated_priority = tc.first;
            construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
            assert(spy.set_priority_calls == 1);
            assert(spy.set_priority_value == tc.second);
        }

        LifetimeServiceObject obj{};
        LifetimeServiceObject* singleton = nullptr;
        LifetimeCtorSpy spy{};
        spy.returned_thread_handle = kLifetimeInvalidThreadHandle;
        construct_lifetime_service(&obj, make_ctor_hooks(singleton, spy));
        assert(obj.thread_handle == kLifetimeInvalidThreadHandle);
        assert(spy.set_priority_calls == 0);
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
    test_http_string_prefix_construct();
    test_network_parse_open_and_getters();
    test_json_typed_accessor();
    test_lifetime_config_read();
    test_lifetime_destruct_dispose_and_adjusters();
    test_lifetime_singleton_and_secondary_offsets();
    test_http_request_build();
    test_http_response_parse();
    test_lifetime_construct();
    std::printf("PASS: test-network\n");
    return 0;
}

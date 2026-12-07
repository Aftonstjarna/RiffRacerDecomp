#include "network.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace rr::recovered::network {
namespace {

std::uint32_t arithmetic_shift_right_2(std::uint32_t value) {
    return (value >> 2) | ((value & 0x80000000u) != 0u ? 0xc0000000u : 0u);
}

bool default_narrow_erase(InlineNarrowText& text,
                          std::uint32_t offset,
                          std::uint32_t count,
                          const HttpResponseStringHooks& hooks) {
    if (offset > text.length) {
        if (hooks.out_of_range != nullptr) {
            hooks.out_of_range("invalid string position", hooks.user_data);
        }
        return false;
    }

    char* base = narrow_text_data(text);
    if (base == nullptr) {
        return false;
    }

    const std::uint32_t remaining = text.length - offset;
    if (remaining > count) {
        if (count == 0u) {
            return true;
        }
        std::memmove(base + offset,
                     base + offset + count,
                     static_cast<std::size_t>(remaining - count));
        text.length -= count;
        base = narrow_text_data(text);
        base[text.length] = '\0';
        return true;
    }

    text.length = offset;
    base = narrow_text_data(text);
    base[offset] = '\0';
    return true;
}

InlineNarrowText* default_append_substring(InlineNarrowText& dst,
                                           const InlineNarrowText& src,
                                           std::uint32_t position,
                                           std::uint32_t count) {
    if (position > src.length) {
        return nullptr;
    }
    std::uint32_t copied = src.length - position;
    if (copied > count) {
        copied = count;
    }
    if (copied == 0u) {
        return &dst;
    }
    const std::uint32_t spare = dst.capacity - dst.length;
    if (copied > spare) {
        return nullptr;
    }
    char* const dst_data = narrow_text_data(dst);
    const char* const src_data = narrow_text_data(src);
    if (dst_data == nullptr || src_data == nullptr) {
        return nullptr;
    }
    std::memmove(dst_data + dst.length, src_data + position, static_cast<std::size_t>(copied));
    dst.length += copied;
    dst_data[dst.length] = '\0';
    return &dst;
}

InlineNarrowText* default_insert_string_range(InlineNarrowText& dst,
                                              std::uint32_t dst_position,
                                              const InlineNarrowText& src,
                                              std::uint32_t src_position,
                                              std::uint32_t count) {
    if (dst_position > dst.length || src_position > src.length) {
        return nullptr;
    }
    std::uint32_t copied = src.length - src_position;
    if (copied > count) {
        copied = count;
    }
    if (copied == 0u) {
        return &dst;
    }
    const std::uint32_t spare = dst.capacity - dst.length;
    if (copied > spare) {
        return nullptr;
    }
    char* const dst_data = narrow_text_data(dst);
    const char* const src_data = narrow_text_data(src);
    if (dst_data == nullptr || src_data == nullptr) {
        return nullptr;
    }
    std::memmove(dst_data + dst_position + copied,
                 dst_data + dst_position,
                 static_cast<std::size_t>(dst.length - dst_position));
    std::memmove(dst_data + dst_position,
                 src_data + src_position,
                 static_cast<std::size_t>(copied));
    dst.length += copied;
    dst_data[dst.length] = '\0';
    return &dst;
}

InlineNarrowText* default_move_construct(InlineNarrowText& dst, InlineNarrowText& src) {
    dst.capacity = 15u;
    dst.length = 0u;
    dst.buffer[0] = 0u;
    if (&dst == &src) {
        return &dst;
    }

    if (src.capacity < 16u) {
        const std::uint32_t copy_bytes = src.length + 1u;
        if (copy_bytes <= sizeof(dst.buffer)) {
            std::memmove(dst.buffer, src.buffer, static_cast<std::size_t>(copy_bytes));
        }
    } else {
        char* heap_ptr = nullptr;
        std::memcpy(&heap_ptr, src.buffer, sizeof(heap_ptr));
        std::memcpy(dst.buffer, &heap_ptr, sizeof(heap_ptr));
        char* const null_ptr = nullptr;
        std::memcpy(src.buffer, &null_ptr, sizeof(null_ptr));
    }

    dst.length = src.length;
    dst.capacity = src.capacity;
    src.capacity = 15u;
    src.length = 0u;
    src.buffer[0] = 0u;
    return &dst;
}

void* ensure_constructed_singleton(std::size_t object_bytes,
                                   const StartupSingletonHooks& hooks) {
    if (hooks.singleton_slot == nullptr) {
        return nullptr;
    }
    if (*hooks.singleton_slot != nullptr) {
        return *hooks.singleton_slot;
    }

    void* const raw = (hooks.allocate != nullptr)
                          ? hooks.allocate(object_bytes, hooks.user_data)
                          : nullptr;
    if (raw == nullptr) {
        *hooks.singleton_slot = nullptr;
        return nullptr;
    }

    void* const constructed = (hooks.construct != nullptr)
                                  ? hooks.construct(raw, hooks.user_data)
                                  : raw;
    *hooks.singleton_slot = constructed;
    return constructed;
}

} // namespace

void init_cloud_storage(WsNetworkCloudStorage& obj) {
    obj.primary_vtable = kCloudStoragePrimaryVtable;
    obj.save_device_vtable = kCloudStorageSaveDeviceVtable;
    obj.save_device_enabled = 1u;
    obj.interface_vtable = kCloudStorageInterfaceVtable;
    obj.state10 = 0u;
    obj.state14 = 0u;
    obj.state18 = 0u;
    obj.state1c = 0u;
    obj.state20 = 0u;
    obj.text.capacity = 0x0000000fu;
    obj.text.length = 0u;
    obj.text.buffer[0] = 0u;
    obj.flag3c = 0u;
}

WsNetworkHttp* init_network_http(WsNetworkHttp& obj,
                                 U32VectorReallocateFn reallocate,
                                 void* user_data) {
    obj.vtable_identity = WsNetworkHttp::kPrimaryVtable;
    obj.items.begin = 0u;
    obj.items.end = 0u;
    obj.items.capacity_end = 0u;

    const std::uint32_t capacity = arithmetic_shift_right_2(obj.items.capacity_end - obj.items.begin);
    if (capacity < kHttpInitialCapacity && reallocate != nullptr) {
        reallocate(obj.items, kHttpInitialCapacity, user_data);
    }
    return &obj;
}

void reset_http_connection(HttpConnection& connection, std::uint32_t value) {
    connection.buffer.end = connection.buffer.begin;
    connection.flag_d0 = 1u;
    connection.value_d4 = value;
    connection.state_64 = 0u;
}

char* narrow_text_data(InlineNarrowText& text) {
    if (text.capacity < 16u) {
        return reinterpret_cast<char*>(text.buffer);
    }
    char* heap_ptr = nullptr;
    std::memcpy(&heap_ptr, text.buffer, sizeof(heap_ptr));
    return heap_ptr;
}

const char* narrow_text_data(const InlineNarrowText& text) {
    if (text.capacity < 16u) {
        return reinterpret_cast<const char*>(text.buffer);
    }
    const char* heap_ptr = nullptr;
    std::memcpy(&heap_ptr, text.buffer, sizeof(heap_ptr));
    return heap_ptr;
}

void set_narrow_text_heap(InlineNarrowText& text,
                          char* heap_ptr,
                          std::uint32_t length,
                          std::uint32_t capacity) {
    std::memcpy(text.buffer, &heap_ptr, sizeof(heap_ptr));
    text.length = length;
    text.capacity = capacity;
}

char* erase_response_string_range(InlineNarrowText& text,
                                  const char* first,
                                  const char* last,
                                  const HttpResponseStringHooks& hooks) {
    const std::uintptr_t base_addr = reinterpret_cast<std::uintptr_t>(narrow_text_data(text));

    std::uint32_t offset = 0u;
    if (first != nullptr) {
        offset = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(first) - base_addr);
    }

    std::uint32_t count = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(last));
    if (last != nullptr) {
        count -= static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(first));
    }

    if (hooks.erase != nullptr) {
        hooks.erase(text, offset, count, hooks.user_data);
    } else if (!default_narrow_erase(text, offset, count, hooks)) {
        return nullptr;
    }

    char* const base_after = narrow_text_data(text);
    return reinterpret_cast<char*>(reinterpret_cast<std::uintptr_t>(base_after) + offset);
}

InlineNarrowText* http_request_header_append(InlineNarrowText* output,
                                             InlineNarrowText* left,
                                             InlineNarrowText* right,
                                             const HttpHeaderAppendHooks& hooks) {
    if (output == nullptr || left == nullptr || right == nullptr) {
        return nullptr;
    }

    const std::uint32_t left_spare = left->capacity - left->length;
    InlineNarrowText* result = nullptr;

    if (right->length > left_spare &&
        right->capacity - right->length >= left->length) {
        result = (hooks.insert_string_range != nullptr)
                     ? hooks.insert_string_range(*right, 0u, *left, 0u, 0xffffffffu, hooks.user_data)
                     : default_insert_string_range(*right, 0u, *left, 0u, 0xffffffffu);
    } else {
        result = (hooks.append_substring != nullptr)
                     ? hooks.append_substring(*left, *right, 0u, 0xffffffffu, hooks.user_data)
                     : default_append_substring(*left, *right, 0u, 0xffffffffu);
    }

    if (result == nullptr) {
        return nullptr;
    }

    if (hooks.move_construct != nullptr) {
        hooks.move_construct(*output, *result, hooks.user_data);
    } else {
        default_move_construct(*output, *result);
    }
    return output;
}

void* select_cloud_device(CloudDeviceSelectionState& state,
                          WsNetworkCloudStorage* storage,
                          std::uint8_t use_cloud) {
    state.active_device = (use_cloud != 0u && storage != nullptr)
                              ? static_cast<void*>(&storage->save_device_vtable)
                              : state.local_device;
    return state.active_device;
}

std::uint32_t select_cloud_device_address(CloudDeviceSelectionState& state,
                                          std::uint32_t object_address,
                                          std::uint8_t use_cloud) {
    std::uint32_t selected = 0u;
    if (use_cloud != 0u && object_address != 0u) {
        selected = object_address + 4u;
    }
    state.active_device_address =
        (selected != 0u) ? selected : state.local_device_address;
    return state.active_device_address;
}

ApplicationService* construct_application_service(ApplicationService* service,
                                                const ApplicationServiceHooks& hooks) {
    if (service == nullptr) {
        return nullptr;
    }

    if (hooks.singleton_slot != nullptr) {
        *hooks.singleton_slot = service;
    }
    if (hooks.publish_singleton != nullptr) {
        hooks.publish_singleton(service, hooks.user_data);
    }

    service->vtable_address = kApplicationServiceVtable;
    service->field_14 = 1u;
    service->field_140 = 0u;
    service->field_144 = 0u;
    for (std::uint32_t& word : service->fields_04_10) {
        word = 0u;
    }
    for (std::uint32_t& word : service->fields_18_38) {
        word = 0u;
    }
    service->field_3c = kApplicationServiceField3cInit;

    if (hooks.clear_bytes != nullptr) {
        hooks.clear_bytes(service->buffer, 0, sizeof(service->buffer), hooks.user_data);
    } else {
        std::memset(service->buffer, 0, sizeof(service->buffer));
    }

    return service;
}

StartupWorkerObject* ensure_startup_worker_singleton(const StartupWorkerHooks& hooks) {
    if (hooks.singleton_slot == nullptr) {
        return nullptr;
    }
    if (*hooks.singleton_slot != nullptr) {
        return *hooks.singleton_slot;
    }

    void* const raw = (hooks.allocate != nullptr)
                          ? hooks.allocate(kStartupWorkerSize, hooks.user_data)
                          : nullptr;
    if (raw == nullptr) {
        *hooks.singleton_slot = nullptr;
        return nullptr;
    }

    StartupWorkerObject* const worker = ::new (raw) StartupWorkerObject{};
    worker->field_04 = 1u;
    worker->field_08 = 0u;
    worker->field_0c = 0u;
    worker->vtable_address = kStartupWorkerVtable;
    worker->field_10 = kEmptyNarrowLiteralVa;
    *hooks.singleton_slot = worker;
    return worker;
}

void* ensure_startup_graphics_singleton(const StartupSingletonHooks& hooks) {
    return ensure_constructed_singleton(kStartupGraphicsSize, hooks);
}

void* ensure_startup_stage_singleton(const StartupSingletonHooks& hooks) {
    return ensure_constructed_singleton(kStartupStageSize, hooks);
}

void* ensure_startup_save_device_singleton(const StartupSingletonHooks& hooks) {
    return ensure_constructed_singleton(kStartupSaveDeviceSize, hooks);
}

namespace {

InlineNarrowText* default_append_range(InlineNarrowText& dst,
                                       const char* ptr,
                                       std::uint32_t count) {
    if (count == 0u) {
        return &dst;
    }
    if (ptr == nullptr) {
        return nullptr;
    }
    const std::uint32_t spare = dst.capacity - dst.length;
    if (count > spare) {
        return nullptr;
    }
    char* const dst_data = narrow_text_data(dst);
    if (dst_data == nullptr) {
        return nullptr;
    }
    std::memmove(dst_data + dst.length, ptr, static_cast<std::size_t>(count));
    dst.length += count;
    dst_data[dst.length] = '\0';
    return &dst;
}

std::uint32_t measure_cstr_u32(const char* text) {
    if (text == nullptr || *text == '\0') {
        return 0u;
    }
    return static_cast<std::uint32_t>(std::strlen(text));
}

} // namespace

// Original VA 0x4b2e60, Decomp/native/http_string_prefix_construct.S.
InlineNarrowText* construct_http_string_prefix(InlineNarrowText* output,
                                               const char* prefix,
                                               const InlineNarrowText* suffix,
                                               const HttpStringPrefixHooks& hooks) {
    if (output == nullptr || prefix == nullptr || suffix == nullptr) {
        return nullptr;
    }

    output->capacity = 15u;
    output->length = 0u;
    output->buffer[0] = 0u;

    const std::uint32_t first_len = measure_cstr_u32(prefix);
    const std::uint32_t current_len = output->length;
    const std::uint32_t required = static_cast<std::uint32_t>(suffix->length + first_len);

    if (current_len <= required && output->capacity != required) {
        const bool reserved = (hooks.reserve != nullptr)
                                  ? hooks.reserve(*output, required, true, hooks.user_data)
                                  : (required != 0u && required <= output->capacity);
        if (reserved) {
            output->length = current_len;
            char* const base = narrow_text_data(*output);
            if (base != nullptr) {
                base[current_len] = '\0';
            }
        }
    }

    const std::uint32_t second_len = measure_cstr_u32(prefix);
    if (hooks.append_range != nullptr) {
        hooks.append_range(*output, prefix, second_len, hooks.user_data);
    } else {
        default_append_range(*output, prefix, second_len);
    }

    if (hooks.append_substring != nullptr) {
        hooks.append_substring(*output, *suffix, 0u, 0xffffffffu, hooks.user_data);
    } else {
        default_append_substring(*output, *suffix, 0u, 0xffffffffu);
    }

    return output;
}

// Original VA 0x56faa0, Decomp/native/network_parse_open.S.
void open_network_parse_services(NetworkParseOpenState& state,
                                 const NetworkParseOpenHooks& hooks) {
    auto alloc_bytes = [&hooks](std::size_t bytes) -> void* {
        return (hooks.allocate != nullptr) ? hooks.allocate(bytes, hooks.user_data) : nullptr;
    };

    if (state.bootstrap_bfcd38 == nullptr) {
        void* const raw = alloc_bytes(kNetworkBootstrapObjectSize);
        if (raw != nullptr) {
            auto* const obj = ::new (raw) NetworkBootstrapObject{};
            state.bootstrap_c0d57c = obj;
            obj->vtable_address = kNetworkBootstrapVtable;
            obj->field_04 = 0u;
            state.bootstrap_bfcd38 = obj;
        } else {
            state.bootstrap_bfcd38 = nullptr;
        }
    }

    if (state.service_bfb610 == nullptr) {
        void* const raw = alloc_bytes(kNetworkServiceObjectSize);
        if (raw != nullptr) {
            state.service_bfb610 = (hooks.construct_service != nullptr)
                                       ? hooks.construct_service(raw, hooks.user_data)
                                       : raw;
        } else {
            state.service_bfb610 = nullptr;
        }
    }

    if (state.cloud_bfcd30 == nullptr) {
        void* const raw = alloc_bytes(sizeof(WsNetworkCloudStorage));
        if (raw != nullptr) {
            if (hooks.construct_cloud_storage != nullptr) {
                state.cloud_bfcd30 = static_cast<WsNetworkCloudStorage*>(
                    hooks.construct_cloud_storage(raw, hooks.user_data));
            } else {
                auto* const cloud = ::new (raw) WsNetworkCloudStorage{};
                init_cloud_storage(*cloud);
                state.cloud_bfcd30 = cloud;
            }
        } else {
            state.cloud_bfcd30 = nullptr;
        }
    }

    if (state.http_c0055c == nullptr) {
        void* const raw = alloc_bytes(sizeof(WsNetworkHttp));
        if (raw != nullptr) {
            if (hooks.construct_network_http != nullptr) {
                state.http_c0055c = static_cast<WsNetworkHttp*>(
                    hooks.construct_network_http(raw, hooks.user_data));
            } else {
                auto* const http = ::new (raw) WsNetworkHttp{};
                state.http_c0055c =
                    init_network_http(*http, hooks.reallocate_http_items, hooks.user_data);
            }
        } else {
            state.http_c0055c = nullptr;
        }
    }

    if (hooks.network_parse_open_import != nullptr) {
        hooks.network_parse_open_import(hooks.user_data);
    }
}

// Original VA 0x56fba0, Decomp/native/network_parse_open.S.
void* get_network_service_secondary_interface(const NetworkParseOpenState& state) {
    if (state.service_bfb610 == nullptr) {
        return nullptr;
    }
    return static_cast<std::uint8_t*>(state.service_bfb610) + 4u;
}

// Original VA 0x56fbb0, Decomp/native/network_parse_open.S.
void* get_network_service_singleton(const NetworkParseOpenState& state) {
    return state.service_bfb610;
}

// Original VA 0x5d0e90, Decomp/native/json_typed_accessor.S.
const char* read_json_typed_string(const void* container,
                                   const char* key,
                                   const JsonTypedAccessorHooks& hooks) {
    const JsonTypedNode* const node =
        (hooks.lookup != nullptr) ? hooks.lookup(container, key, hooks.user_data) : nullptr;
    if (node == nullptr || node->type != kJsonStringTypeTag) {
        return hooks.empty_sentinel;
    }
    return node->payload;
}

// Original VA 0x5d0e90 (32-bit address model), Decomp/native/json_typed_accessor.S.
std::uint32_t read_json_typed_value32(const void* container,
                                      std::uint32_t key,
                                      const JsonTypedAccessor32Hooks& hooks) {
    const JsonTypedNode32* const node =
        (hooks.lookup != nullptr) ? hooks.lookup(container, key, hooks.user_data) : nullptr;
    if (node == nullptr || node->type != kJsonStringTypeTag) {
        return hooks.empty_sentinel;
    }
    return node->payload;
}

// Original VA 0x44e470, Decomp/native/lifetime_config_read.S.
bool read_lifetime_config(LifetimeServiceObject& obj,
                          const LifetimeConfigReadHooks& hooks) {
    if (hooks.fopen_s == nullptr) {
        return false;
    }

    bool matched = false;
    void* file = nullptr;
    if (hooks.fopen_s(&file, hooks.primary_path, hooks.open_mode, hooks.user_data) != 0) {
        if (hooks.fopen_s(&file, hooks.fallback_path, hooks.open_mode, hooks.user_data) != 0) {
            return false;
        }
    }
    if (file == nullptr) {
        return false;
    }

    auto close_file = [&]() {
        if (hooks.fclose != nullptr) {
            hooks.fclose(file, hooks.user_data);
        }
    };

    if (hooks.fseek == nullptr || hooks.ftell == nullptr || hooks.fread == nullptr) {
        close_file();
        return false;
    }

    if (hooks.fseek(file, 0L, 2 /* SEEK_END */, hooks.user_data) != 0) {
        close_file();
        return false;
    }

    const long file_size = hooks.ftell(file, hooks.user_data);
    if (file_size <= 0L) {
        close_file();
        return false;
    }

    if (hooks.fseek(file, 0L, 0 /* SEEK_SET */, hooks.user_data) != 0) {
        close_file();
        return false;
    }

    const std::size_t size_bytes = static_cast<std::size_t>(file_size);
    const bool use_custom_alloc = (hooks.alloc_array != nullptr);
    char* const buffer = use_custom_alloc
                             ? static_cast<char*>(hooks.alloc_array(size_bytes + 1u, hooks.user_data))
                             : ::new (std::nothrow) char[size_bytes + 1u];
    if (buffer == nullptr) {
        close_file();
        return false;
    }

    const std::size_t bytes_read = hooks.fread(buffer, 1u, size_bytes, file, hooks.user_data);
    if (bytes_read == size_bytes) {
        buffer[bytes_read] = '\0';
        if (hooks.config_table != nullptr) {
            for (const LifetimeConfigTableEntry* entry = hooks.config_table;
                 entry->name != nullptr;
                 ++entry) {
                const std::size_t name_len = std::strlen(entry->name);
                const int cmp = (hooks.strncmp_fn != nullptr)
                                    ? hooks.strncmp_fn(entry->name, buffer, name_len, hooks.user_data)
                                    : std::strncmp(entry->name, buffer, name_len);
                if (cmp == 0) {
                    matched = true;
                    obj.config_value_24 = entry->value_24;
                    obj.config_flag_28 = entry->flag_28;
                    obj.config_flag_29 = entry->flag_29;
                    break;
                }
            }
        }
    }

    if (use_custom_alloc) {
        if (hooks.free_array != nullptr) {
            hooks.free_array(buffer, hooks.user_data);
        }
    } else {
        ::delete[] buffer;
    }

    close_file();
    return matched;
}

// Original VA 0x44eb10, Decomp/native/lifetime_destruct.S.
void destruct_lifetime_service(LifetimeServiceObject& obj,
                               const LifetimeDestructHooks& hooks) {
    obj.primary_vtable = kLifetimePrimaryVtable;
    obj.secondary16_vtable = kLifetimeSecondary16Vtable;
    obj.secondary20_vtable = kLifetimeSecondary20Vtable;

    if (hooks.wait_for_single_object != nullptr) {
        hooks.wait_for_single_object(obj.idle_event, kLifetimeWaitInfinite, hooks.user_data);
    }

    obj.stop_flag = 1u;

    if (hooks.reset_event != nullptr) {
        hooks.reset_event(obj.idle_event, hooks.user_data);
    }
    if (hooks.set_event != nullptr) {
        hooks.set_event(obj.wake_event, hooks.user_data);
    }
    if (hooks.wait_for_single_object != nullptr) {
        hooks.wait_for_single_object(obj.thread_handle, kLifetimeWaitInfinite, hooks.user_data);
    }
    if (hooks.destroy_embedded_member != nullptr) {
        hooks.destroy_embedded_member(obj.embedded_member_130, hooks.user_data);
    }

    obj.secondary20_vtable = kLifetimeBase20Vtable;
    if (hooks.close_handle != nullptr) {
        hooks.close_handle(obj.thread_handle, hooks.user_data);
    }

    obj.secondary16_vtable = kLifetimeBase16Vtable;
    obj.primary_vtable = kLifetimeStorageBaseVtable;

    if (obj.strings.begin != 0u) {
        if (hooks.destroy_narrow_range != nullptr) {
            hooks.destroy_narrow_range(obj.strings.begin, obj.strings.end, hooks.user_data);
        }
        if (hooks.delete_storage != nullptr) {
            hooks.delete_storage(obj.strings.begin, hooks.user_data);
        }
        obj.strings.begin = 0u;
        obj.strings.end = 0u;
        obj.strings.capacity_end = 0u;
    }

    obj.primary_vtable = kLifetimeFinalBaseVtable;
    if (hooks.singleton_slot != nullptr) {
        *hooks.singleton_slot = nullptr;
    }
}

// Original VA 0x44eae0, Decomp/native/lifetime_dispose.S.
LifetimeServiceObject* dispose_lifetime_service(LifetimeServiceObject* obj,
                                                std::uint32_t flags,
                                                const LifetimeDestructHooks& hooks) {
    if (obj == nullptr) {
        return nullptr;
    }
    destruct_lifetime_service(*obj, hooks);
    if ((flags & 1u) != 0u && hooks.delete_object != nullptr) {
        hooks.delete_object(obj, hooks.user_data);
    }
    return obj;
}

// Original VA 0x45004f, Decomp/native/lifetime_adjust16.S.
LifetimeServiceObject* dispose_lifetime_service_from_secondary16(
    void* secondary16_ptr,
    std::uint32_t flags,
    const LifetimeDestructHooks& hooks) {
    if (secondary16_ptr == nullptr) {
        return nullptr;
    }
    auto* const complete = reinterpret_cast<LifetimeServiceObject*>(
        static_cast<std::uint8_t*>(secondary16_ptr) - kLifetimeSecondary16Offset);
    return dispose_lifetime_service(complete, flags, hooks);
}

// Original VA 0x450057, Decomp/native/lifetime_adjust20.S.
LifetimeServiceObject* dispose_lifetime_service_from_secondary20(
    void* secondary20_ptr,
    std::uint32_t flags,
    const LifetimeDestructHooks& hooks) {
    if (secondary20_ptr == nullptr) {
        return nullptr;
    }
    auto* const complete = reinterpret_cast<LifetimeServiceObject*>(
        static_cast<std::uint8_t*>(secondary20_ptr) - kLifetimeSecondary20Offset);
    return dispose_lifetime_service(complete, flags, hooks);
}

// Original VA 0x44ebe0, Decomp/native/lifetime_initialize_global.S.
LifetimeServiceObject* ensure_lifetime_service_singleton(const LifetimeSingletonHooks& hooks) {
    if (hooks.singleton_slot == nullptr) {
        return nullptr;
    }
    if (*hooks.singleton_slot != nullptr) {
        return *hooks.singleton_slot;
    }

    void* const raw = (hooks.allocate != nullptr)
                          ? hooks.allocate(kLifetimeObjectSize, hooks.user_data)
                          : nullptr;
    if (raw == nullptr) {
        *hooks.singleton_slot = nullptr;
        return nullptr;
    }

    auto* const allocated = static_cast<LifetimeServiceObject*>(raw);
    LifetimeServiceObject* const constructed =
        (hooks.construct != nullptr) ? hooks.construct(allocated, hooks.user_data) : allocated;
    *hooks.singleton_slot = constructed;
    return constructed;
}

// Original VA 0x44f0c0, Decomp/native/secondary_interface_offset_16c_get.S.
void* get_secondary_interface_offset_16c(LifetimeServiceObject* obj) {
    if (obj == nullptr) {
        return nullptr;
    }
    return reinterpret_cast<std::uint8_t*>(obj) + kSecondaryInterfaceOffset16c;
}

const void* get_secondary_interface_offset_16c(const LifetimeServiceObject* obj) {
    if (obj == nullptr) {
        return nullptr;
    }
    return reinterpret_cast<const std::uint8_t*>(obj) + kSecondaryInterfaceOffset16c;
}

// Original VA 0x44f0d0, Decomp/native/secondary_interface_offset_26c_get.S.
void* get_secondary_interface_offset_26c(LifetimeServiceObject* obj) {
    if (obj == nullptr) {
        return nullptr;
    }
    return reinterpret_cast<std::uint8_t*>(obj) + kSecondaryInterfaceOffset26c;
}

const void* get_secondary_interface_offset_26c(const LifetimeServiceObject* obj) {
    if (obj == nullptr) {
        return nullptr;
    }
    return reinterpret_cast<const std::uint8_t*>(obj) + kSecondaryInterfaceOffset26c;
}

namespace {

int ascii_strncasecmp(const char* lhs, const char* rhs, std::size_t count) {
    for (std::size_t i = 0u; i < count; ++i) {
        unsigned char a = static_cast<unsigned char>(lhs[i]);
        unsigned char b = static_cast<unsigned char>(rhs[i]);
        if (a >= 'A' && a <= 'Z') {
            a = static_cast<unsigned char>(a + ('a' - 'A'));
        }
        if (b >= 'A' && b <= 'Z') {
            b = static_cast<unsigned char>(b + ('a' - 'A'));
        }
        if (a != b) {
            return static_cast<int>(a) - static_cast<int>(b);
        }
        if (a == '\0') {
            return 0;
        }
    }
    return 0;
}

void reset_client_connection(HttpClientConnection& connection, std::uint32_t error_code) {
    connection.response_buffer.clear();
    connection.flag_d0 = 1u;
    connection.error_code_d4 = error_code;
    connection.state_64 = kHttpStateIdle;
}

void write_utf16le_unit(std::uint8_t* dst, std::size_t index, std::uint16_t unit) {
    dst[index * 2u] = static_cast<std::uint8_t>(unit & 0xffu);
    dst[index * 2u + 1u] = static_cast<std::uint8_t>((unit >> 8u) & 0xffu);
}

void copy_fallback_username(std::uint16_t* dst) {
    static constexpr char kFallback[] = "Username";
    for (std::size_t i = 0u; i < sizeof(kFallback); ++i) {
        dst[i] = static_cast<std::uint16_t>(static_cast<unsigned char>(kFallback[i]));
    }
}

std::uint32_t map_primary_language_code(std::uint16_t lang_id) {
    const std::uint16_t primary = static_cast<std::uint16_t>(lang_id & 0x03ffu);
    // Exact jump table from Game.exe 0x44eab8 (index bytes) and 0x44ea6c (targets).
    switch (primary) {
    case 0x01u: // LANG_ARABIC
        return 0x13u;
    case 0x04u: { // LANG_CHINESE (SUBLANG_CHINESE_TRADITIONAL 0x0400 -> 8, else 7)
        const std::uint32_t sublang_shifted = static_cast<std::uint32_t>(lang_id & 0xfc00u);
        return (sublang_shifted == 0x0400u) ? 0x08u : 0x07u;
    }
    case 0x06u: // LANG_DANISH
        return 0x0fu;
    case 0x07u: // LANG_GERMAN
        return 0x02u;
    case 0x09u: // LANG_ENGLISH
        return 0x00u;
    case 0x0au: // LANG_SPANISH
        return 0x04u;
    case 0x0bu: // LANG_FINNISH
        return 0x10u;
    case 0x0cu: // LANG_FRENCH
        return 0x01u;
    case 0x10u: // LANG_ITALIAN
        return 0x03u;
    case 0x11u: // LANG_JAPANESE
        return 0x05u;
    case 0x12u: // LANG_KOREAN
        return 0x09u;
    case 0x13u: // LANG_DUTCH
        return 0x06u;
    case 0x14u: // LANG_NORWEGIAN
        return 0x12u;
    case 0x15u: // LANG_POLISH
        return 0x0du;
    case 0x16u: // LANG_PORTUGUESE
        return 0x0au;
    case 0x19u: // LANG_RUSSIAN
        return 0x0bu;
    case 0x1du: // LANG_SWEDISH
        return 0x0eu;
    case 0x1fu: // LANG_TURKISH
        return 0x11u;
    default:
        return 0x00u;
    }
}

bool is_english_flag28_sublang(std::uint16_t sublang) {
    return sublang == 0x02u || sublang == 0x03u || sublang == 0x05u || sublang == 0x06u;
}

bool is_iberian_flag29_sublang(std::uint16_t sublang) {
    switch (sublang) {
    case 0x01u:
    case 0x02u:
    case 0x04u:
    case 0x05u:
    case 0x06u:
    case 0x07u:
    case 0x08u:
    case 0x09u:
    case 0x0au:
    case 0x0bu:
    case 0x0cu:
    case 0x0du:
    case 0x0eu:
    case 0x0fu:
    case 0x10u:
    case 0x11u:
    case 0x12u:
    case 0x13u:
    case 0x15u:
        return true;
    default:
        return false;
    }
}

} // namespace

// Original VA 0x5c1790, Decomp/native/http_request_build.S.
void build_and_send_http_request(HttpClientConnection& connection,
                                 const HttpRequestBuildHooks& hooks) {
    if (connection.request_method == kHttpMethodGet) {
        std::string request;
        request += "GET ";
        request += connection.path;
        request += " HTTP/1.1\r\nHost: ";
        request += connection.host;
        request += "\r\nConnection: Close\r\nUser-Agent: ";
        request += kHttpUserAgent;
        request += "\r\n";
        request += connection.extra_headers;
        request += "\r\n";

        const bool sent =
            (hooks.socket_send != nullptr) &&
            hooks.socket_send(request.data(),
                              static_cast<std::uint32_t>(request.size()),
                              hooks.user_data);
        if (!sent) {
            const std::uint32_t err =
                (hooks.socket_get_last_error != nullptr)
                    ? hooks.socket_get_last_error(hooks.user_data)
                    : 0u;
            reset_client_connection(connection, err);
            return;
        }
        connection.state_64 = kHttpStatePendingResponse;
        return;
    }

    if (connection.request_method == kHttpMethodPost) {
        std::string header;
        header += "POST ";
        header += connection.path;
        header += " HTTP/1.1\r\nHost: ";
        header += connection.host;
        header += "\r\nConnection: Close\r\nUser-Agent: ";
        header += kHttpUserAgent;
        header += "\r\n";

        char content_length_buf[0x100]{};
        std::snprintf(content_length_buf,
                      sizeof(content_length_buf),
                      "Content-Length: %u\r\n",
                      connection.post_body_size);
        header += content_length_buf;
        header += connection.extra_headers;
        header += "\r\n";

        const bool header_sent =
            (hooks.socket_send != nullptr) &&
            hooks.socket_send(header.data(),
                              static_cast<std::uint32_t>(header.size()),
                              hooks.user_data);
        const bool body_sent =
            header_sent &&
            hooks.socket_send(connection.post_body,
                              connection.post_body_size,
                              hooks.user_data);
        if (!body_sent) {
            const std::uint32_t err =
                (hooks.socket_get_last_error != nullptr)
                    ? hooks.socket_get_last_error(hooks.user_data)
                    : 0u;
            reset_client_connection(connection, err);
            return;
        }
        connection.state_64 = kHttpStatePendingResponse;
        return;
    }

    // Any method other than 0 (GET) or 1 (POST) transitions directly to state 2.
    connection.state_64 = kHttpStatePendingResponse;
}

// Original VA 0x5c1d70, Decomp/native/http_response_parse.S.
void parse_http_response(HttpClientConnection& connection,
                         const HttpResponseParseHooks& hooks) {
    const std::uint32_t available =
        (hooks.socket_available != nullptr)
            ? hooks.socket_available(hooks.user_data)
            : 0u;

    connection.response_buffer.clear();
    const std::uint32_t needed = static_cast<std::uint32_t>(available + 1u);
    if (connection.response_buffer.capacity() < needed) {
        connection.response_buffer.reserve(needed);
    }

    if (hooks.socket_receive != nullptr) {
        hooks.socket_receive(connection.response_buffer, available, hooks.user_data);
    }

    if (connection.response_buffer.empty()) {
        reset_client_connection(connection, kHttpParseErrorCode);
        return;
    }

    connection.response_buffer.push_back(0u);
    const char* const buf = reinterpret_cast<const char*>(connection.response_buffer.data());

    const char* const hdr_end = std::strstr(buf, "\r\n\r\n");
    if (hdr_end == nullptr) {
        connection.has_body = false;
        connection.body_offset = 0u;
        reset_client_connection(connection, kHttpParseErrorCode);
        return;
    }

    connection.has_body = true;
    connection.body_offset = static_cast<std::size_t>((hdr_end + 4) - buf);

    const char* const first_crlf = std::strstr(buf, "\r\n");
    const char* const first_space = std::strchr(buf, ' ');
    if (ascii_strncasecmp(buf, "HTTP/", 5u) != 0 ||
        first_space == nullptr ||
        first_crlf == nullptr ||
        (first_crlf - first_space) <= 4) {
        reset_client_connection(connection, kHttpParseErrorCode);
        return;
    }

    const signed char d1 = static_cast<signed char>(first_space[1]);
    const signed char d2 = static_cast<signed char>(first_space[2]);
    const signed char d3 = static_cast<signed char>(first_space[3]);
    if (d1 < '0' || d1 > '9' || d2 < '0' || d2 > '9' || d3 < '0' || d3 > '9') {
        reset_client_connection(connection, kHttpParseErrorCode);
        return;
    }

    const std::uint32_t status =
        static_cast<std::uint32_t>((d1 - '0') * 100 + (d2 - '0') * 10 + (d3 - '0'));

    if (status < 300u || status > 399u || connection.redirect_limit == 0u) {
        connection.status_code_d8 = status;
        connection.state_64 = kHttpStateIdle;
        connection.flag_d0 = 1u;
        return;
    }

    // 3xx redirect with remaining redirect budget.
    connection.flag_d0 = 1u;
    const bool got_location =
        (hooks.get_header != nullptr) &&
        hooks.get_header("Location", connection.host, hooks.user_data);
    if (!got_location) {
        reset_client_connection(connection, kHttpParseErrorCode);
        return;
    }

    if (ascii_strncasecmp(connection.host.c_str(), "http://", 7u) != 0) {
        reset_client_connection(connection, kHttpParseErrorCode);
        return;
    }

    connection.host.erase(0u, 7u);

    const std::size_t slash_pos = connection.host.find('/');
    if (slash_pos == std::string::npos) {
        connection.path = "/";
    } else {
        connection.path = connection.host.substr(slash_pos);
        connection.host.erase(slash_pos);
    }

    std::uint32_t port = kHttpDefaultPort;
    const std::size_t colon_pos = connection.host.find(':');
    if (colon_pos != std::string::npos) {
        const int parsed_port = std::atoi(connection.host.c_str() + colon_pos + 1u);
        connection.host.erase(colon_pos);
        if (static_cast<std::uint32_t>(parsed_port) - 1u > 0xfffdu) {
            reset_client_connection(connection, kHttpParseErrorCode);
            return;
        }
        port = static_cast<std::uint16_t>(parsed_port);
    }

    --connection.redirect_limit;
    const bool connected =
        (hooks.socket_connect != nullptr) &&
        hooks.socket_connect(connection.host.c_str(), port, hooks.user_data);
    if (!connected) {
        const std::uint32_t err =
            (hooks.socket_get_last_error != nullptr)
                ? hooks.socket_get_last_error(hooks.user_data)
                : 0u;
        reset_client_connection(connection, err);
        return;
    }

    connection.flag_d0 = 0u;
    connection.state_64 = kHttpStatePendingSend;
}

// Original VA 0x44e5d0, Decomp/native/lifetime_construct.S.
LifetimeServiceObject* construct_lifetime_service(LifetimeServiceObject* obj,
                                                  const LifetimeConstructHooks& hooks) {
    if (obj == nullptr) {
        return nullptr;
    }

    if (hooks.singleton_slot != nullptr) {
        *hooks.singleton_slot = obj;
    }

    obj->strings.begin = 0u;
    obj->strings.end = 0u;
    obj->strings.capacity_end = 0u;

    obj->secondary16_vtable = kLifetimeBase16Vtable;
    obj->secondary20_vtable = kLifetimeBase20Vtable;
    obj->thread_priority = 1u;
    obj->thread_handle = 0u;
    obj->thread_id = 0u;

    obj->primary_vtable = kLifetimePrimaryVtable;
    obj->secondary16_vtable = kLifetimeSecondary16Vtable;
    obj->secondary20_vtable = kLifetimeSecondary20Vtable;
    obj->config_value_24 = kLifetimeDefaultConfigValue;
    obj->config_flag_28 = 0u;
    obj->config_flag_29 = 0u;
    obj->field_2c = kLifetimeDefaultField2c;

    if (hooks.construct_embedded_member != nullptr) {
        hooks.construct_embedded_member(obj->embedded_member_130, hooks.user_data);
    }

    obj->field_384 = 0u;
    obj->field_388 = 0u;
    obj->stop_flag = 0u;

    // Resolve user display/SAM name into two 64-UTF16LE buffers at +0x30 and +0xb0.
    std::uint16_t stack_buf[0x100]{};
    std::uint16_t* active_buf = stack_buf;
    std::uint32_t name_len = 0x100u;
    bool used_custom_alloc = false;

    const bool got_display =
        (hooks.get_user_name_ex_w != nullptr) &&
        hooks.get_user_name_ex_w(kLifetimeNameDisplay, active_buf, &name_len, hooks.user_data);

    if (!got_display) {
        const std::uint32_t last_err =
            (hooks.get_last_error != nullptr) ? hooks.get_last_error(hooks.user_data) : 0u;
        if (last_err == kLifetimeErrorMoreData) {
            const std::uint32_t alloc_bytes =
                (name_len > 0x7fffffffu) ? 0xffffffffu : (name_len * 2u);
            std::uint16_t* heap_buf = nullptr;
            if (hooks.alloc_array != nullptr) {
                used_custom_alloc = true;
                heap_buf = static_cast<std::uint16_t*>(
                    hooks.alloc_array(static_cast<std::size_t>(alloc_bytes), hooks.user_data));
            } else {
                const std::size_t units = (static_cast<std::size_t>(alloc_bytes) + 1u) / 2u;
                heap_buf = ::new (std::nothrow) std::uint16_t[units]();
            }
            if (heap_buf != nullptr) {
                active_buf = heap_buf;
                const bool retry_ok =
                    (hooks.get_user_name_ex_w != nullptr) &&
                    hooks.get_user_name_ex_w(
                        kLifetimeNameDisplay, active_buf, &name_len, hooks.user_data);
                if (!retry_ok) {
                    // Original copies L"Username" into stack_buf while leaving active_buf pointing
                    // at heap_buf; keep exact original target buffer behavior.
                    copy_fallback_username(stack_buf);
                }
            } else {
                copy_fallback_username(stack_buf);
            }
        } else {
            name_len = 0x100u;
            const bool got_sam =
                (hooks.get_user_name_ex_w != nullptr) &&
                hooks.get_user_name_ex_w(
                    kLifetimeNameSamCompatible, stack_buf, &name_len, hooks.user_data);
            if (!got_sam) {
                copy_fallback_username(stack_buf);
            }
        }
    }

    // First 64-unit buffer at +0x30..+0xaf.
    std::uint8_t* const buf0 = obj->user_name_buffers;
    if (name_len >= 0x40u) {
        for (std::size_t i = 0u; i < 0x40u; ++i) {
            write_utf16le_unit(buf0, i, active_buf[i]);
        }
        write_utf16le_unit(buf0, 0x3fu, 0u);
    } else {
        for (std::size_t i = 0u; i < name_len; ++i) {
            write_utf16le_unit(buf0, i, active_buf[i]);
        }
        write_utf16le_unit(buf0, name_len, 0u);
    }

    // Second 64-unit buffer at +0xb0..+0x12f.
    std::uint8_t* const buf1 = obj->user_name_buffers + 0x80u;
    const std::uint32_t clamped_len = (name_len >= 0x40u) ? 0x3fu : name_len;
    for (std::uint32_t i = 0u; i < clamped_len; ++i) {
        write_utf16le_unit(buf1, i, active_buf[i]);
    }
    write_utf16le_unit(buf1, clamped_len, 0u);

    if (active_buf != stack_buf) {
        if (used_custom_alloc) {
            if (hooks.free_array != nullptr) {
                hooks.free_array(active_buf, hooks.user_data);
            }
        } else {
            ::delete[] active_buf;
        }
    }

    // Map Windows LANGID to config_value_24, config_flag_28, config_flag_29.
    const std::uint16_t lang_id =
        (hooks.get_user_default_lang_id != nullptr)
            ? hooks.get_user_default_lang_id(hooks.user_data)
            : 0u;
    obj->config_value_24 = map_primary_language_code(lang_id);

    const std::uint16_t primary = static_cast<std::uint16_t>(lang_id & 0x03ffu);
    const std::uint16_t sublang = static_cast<std::uint16_t>(lang_id >> 10u);
    if (primary == 0x09u && is_english_flag28_sublang(sublang)) {
        obj->config_flag_28 = 1u;
    }
    if ((primary == 0x16u || primary == 0x0au) && is_iberian_flag29_sublang(sublang)) {
        obj->config_flag_29 = 1u;
    }

    if (hooks.read_config != nullptr) {
        hooks.read_config(*obj, hooks.user_data);
    } else if (hooks.config_read_hooks != nullptr) {
        read_lifetime_config(*obj, *hooks.config_read_hooks);
    }

    obj->wake_event =
        (hooks.create_event != nullptr)
            ? hooks.create_event(0u, 0, 0, nullptr, hooks.user_data)
            : 0u;
    obj->idle_event =
        (hooks.create_event != nullptr)
            ? hooks.create_event(0u, 1, 1, nullptr, hooks.user_data)
            : 0u;

    obj->thread_handle =
        (hooks.begin_thread_ex != nullptr)
            ? hooks.begin_thread_ex(0u,
                                    0u,
                                    kLifetimeThreadDispatchVa,
                                    &obj->secondary20_vtable,
                                    0u,
                                    &obj->thread_id,
                                    hooks.user_data)
            : kLifetimeInvalidThreadHandle;

    if (obj->thread_handle != kLifetimeInvalidThreadHandle &&
        hooks.set_thread_priority != nullptr) {
        std::int32_t win32_priority = 0;
        if (obj->thread_priority == 0u) {
            win32_priority = -1;
        } else if (obj->thread_priority == 1u) {
            win32_priority = 0;
        } else if (obj->thread_priority == 2u) {
            win32_priority = 1;
        }
        hooks.set_thread_priority(obj->thread_handle, win32_priority, hooks.user_data);
    }

    return obj;
}

} // namespace rr::recovered::network

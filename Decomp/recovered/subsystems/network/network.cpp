#include "network.hpp"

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

} // namespace rr::recovered::network

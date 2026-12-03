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

} // namespace rr::recovered::network

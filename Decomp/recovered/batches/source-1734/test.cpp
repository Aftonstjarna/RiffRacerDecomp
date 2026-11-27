#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

using riff_recovered::ResourceManager;
using riff_recovered::ResourceRecord;
using riff_recovered::ResourceVector16;
using riff_recovered::ResourceVector8;

// ---------------------------------------------------------------------------
// Freestanding test support.  The trusted harness provides test_write and the
// original routine; this file supplies only the small memory helpers the
// compiler may emit for fixtures and comparisons.
// ---------------------------------------------------------------------------
extern "C" void test_write(const char*, unsigned);
extern "C" int test_main();

extern "C" void* memcpy(void* destination, const void* source, unsigned count) {
  unsigned char* out = static_cast<unsigned char*>(destination);
  const unsigned char* in = static_cast<const unsigned char*>(source);
  for (unsigned i = 0; i != count; ++i) out[i] = in[i];
  return destination;
}

extern "C" void* memset(void* destination, int value, unsigned count) {
  unsigned char* out = static_cast<unsigned char*>(destination);
  const unsigned char byte = static_cast<unsigned char>(value);
  for (unsigned i = 0; i != count; ++i) out[i] = byte;
  return destination;
}

static unsigned text_length(const char* text) {
  unsigned n = 0;
  while (text[n] != '\0') ++n;
  return n;
}

static void print(const char* text) { test_write(text, text_length(text)); }

static bool bytes_equal(const void* left, const void* right, unsigned count) {
  const unsigned char* a = static_cast<const unsigned char*>(left);
  const unsigned char* b = static_cast<const unsigned char*>(right);
  for (unsigned i = 0; i != count; ++i)
    if (a[i] != b[i]) return false;
  return true;
}

static bool words_equal(const int16_t* left, const int16_t* right, int count) {
  for (int i = 0; i != count; ++i)
    if (left[i] != right[i]) return false;
  return true;
}

static bool records_equal(const ResourceRecord* left, const ResourceRecord* right,
                          int count) {
  for (int i = 0; i != count; ++i) {
    if (left[i].pool_offset != right[i].pool_offset) return false;
    if (left[i].reference_count != right[i].reference_count) return false;
  }
  return true;
}

// Original reference routine at VA 0x41BF60: ECX=manager, one stack argument,
// callee pops four bytes, EAX is the sign-extended handle.
extern "C" int32_t RIFF_RECOVERED_THISCALL
original_resource_manager_insert(ResourceManager* manager,
                                 const ResourceRecord* source);

// ---------------------------------------------------------------------------
// Dependency doubles for the recovered source.  The original helper VAs are
// larger, unaccepted routines; these doubles let the recovered implementation's
// growth/copy paths be checked without claiming those routines.
// ---------------------------------------------------------------------------
namespace {
const int kMapCapacity = 32768 + 64;
const int kFreeCapacity = 64;
}

struct ManagerFixture {
  ResourceManager manager;
  int16_t handle_map[kMapCapacity];
  int16_t slot_map[kMapCapacity];
  int16_t free_list[kFreeCapacity];
  ResourceRecord records[kMapCapacity];
  unsigned char tail[64];
};

// File-scope storage keeps the large poisoned fixtures off the freestanding
// test stack.  The cases are sequential, so the three workspaces can be reused.
static ManagerFixture g_original_fixture;
static ManagerFixture g_recovered_fixture;
static ManagerFixture g_expected_fixture;

static unsigned char test_arena[1024];

extern "C" {
unsigned char* riff_recovered_pool_arena = test_arena;
}

static int hook_record_resize_calls;
static ResourceVector8* hook_record_vector;
static int32_t hook_record_new_size;

static int hook_u16_resize_calls;
static ResourceVector16* hook_u16_vectors[4];
static int32_t hook_u16_sizes[4];
static int16_t hook_u16_fills[4];

static int hook_release_calls;
static ResourceRecord* hook_release_slot;

static int hook_allocate_calls;
static ResourceRecord* hook_allocate_slot;
static const char* hook_allocate_text;
static int32_t hook_allocate_new_offset;

static int32_t vector16_count(const ResourceVector16& vector) {
  const uintptr_t difference = reinterpret_cast<uintptr_t>(vector.end) -
                               reinterpret_cast<uintptr_t>(vector.begin);
  return static_cast<int32_t>(difference) >> 1;
}

static int32_t record_count(const ResourceVector8& vector) {
  const uintptr_t difference = reinterpret_cast<uintptr_t>(vector.end) -
                               reinterpret_cast<uintptr_t>(vector.begin);
  return static_cast<int32_t>(difference) >> 3;
}

static uint32_t rounded_growth(int32_t index) {
  return (static_cast<uint32_t>(index) + 8u) & 0xfffffff8u;
}

static void reset_hooks() {
  hook_record_resize_calls = 0;
  hook_record_vector = 0;
  hook_record_new_size = 0;

  hook_u16_resize_calls = 0;
  for (int i = 0; i != 4; ++i) {
    hook_u16_vectors[i] = 0;
    hook_u16_sizes[i] = 0;
    hook_u16_fills[i] = 0;
  }

  hook_release_calls = 0;
  hook_release_slot = 0;

  hook_allocate_calls = 0;
  hook_allocate_slot = 0;
  hook_allocate_text = 0;
  hook_allocate_new_offset = 0;
}

extern "C" void riff_recovered_record_vector_resize(ResourceVector8* vector,
                                                     int32_t new_size) {
  const int old_size = record_count(*vector);
  ++hook_record_resize_calls;
  hook_record_vector = vector;
  hook_record_new_size = new_size;

  if (new_size > old_size) {
    for (int i = old_size; i != new_size; ++i) {
      vector->begin[i].pool_offset = 0;
      vector->begin[i].reference_count = 0;
    }
  }
  vector->end = vector->begin + new_size;
}

extern "C" void riff_recovered_u16_vector_resize(ResourceVector16* vector,
                                                  int32_t new_size,
                                                  int16_t fill_value) {
  const int old_size = vector16_count(*vector);
  const int call = hook_u16_resize_calls;
  if (call < 4) {
    hook_u16_vectors[call] = vector;
    hook_u16_sizes[call] = new_size;
    hook_u16_fills[call] = fill_value;
  }
  ++hook_u16_resize_calls;

  if (new_size > old_size) {
    for (int i = old_size; i != new_size; ++i) vector->begin[i] = fill_value;
  }
  vector->end = vector->begin + new_size;
}

extern "C" void riff_recovered_pool_slot_release(ResourceRecord* slot) {
  ++hook_release_calls;
  hook_release_slot = slot;
  slot->pool_offset = 0;
}

extern "C" void riff_recovered_pool_string_allocate(ResourceRecord* slot,
                                                     const char* text) {
  ++hook_allocate_calls;
  hook_allocate_slot = slot;
  hook_allocate_text = text;
  slot->pool_offset = hook_allocate_new_offset;
}

extern "C" RIFF_RECOVERED_NORETURN void riff_recovered_bounds_failure() {
  const char message[] = "FAIL: recovered manager bounds check fired\n";
  test_write(message, sizeof(message) - 1);
  __builtin_trap();
}

// ---------------------------------------------------------------------------
// Fixture construction and logical comparison.
// ---------------------------------------------------------------------------
struct CaseSpec {
  uint16_t live_records;
  uint16_t max_records;
  uint16_t next_fresh_handle;

  int32_t record_size;
  int32_t slot_map_size;
  int32_t handle_map_size;
  int32_t free_count;
  int16_t free_values[4];

  int32_t dest_offset;
  uint32_t dest_refcount;

  int32_t source_offset;
  uint32_t source_refcount;

  int32_t allocate_offset;
  bool self_source;
};

static void build_fixture(ManagerFixture& fixture, const CaseSpec& spec) {
  unsigned char* const raw = reinterpret_cast<unsigned char*>(&fixture);
  memset(raw, 0xa5, sizeof(fixture));

  for (int i = 0; i != kMapCapacity; ++i) {
    fixture.handle_map[i] = static_cast<int16_t>(0x5a5a);
    fixture.slot_map[i] = static_cast<int16_t>(0x6b6b);
    fixture.records[i].pool_offset = static_cast<int32_t>(0x5a5a5a5au);
    fixture.records[i].reference_count = 0xa5a5a5a5u;
  }
  for (int i = 0; i != kFreeCapacity; ++i)
    fixture.free_list[i] = static_cast<int16_t>(0x7c7c);

  fixture.manager.handle_to_slot.begin = fixture.handle_map;
  fixture.manager.handle_to_slot.end = fixture.handle_map + spec.handle_map_size;
  fixture.manager.handle_to_slot.capacity = fixture.handle_map + kMapCapacity;

  fixture.manager.slot_to_handle.begin = fixture.slot_map;
  fixture.manager.slot_to_handle.end = fixture.slot_map + spec.slot_map_size;
  fixture.manager.slot_to_handle.capacity = fixture.slot_map + kMapCapacity;

  fixture.manager.free_handles.begin = fixture.free_list;
  fixture.manager.free_handles.end = fixture.free_list + spec.free_count;
  fixture.manager.free_handles.capacity = fixture.free_list + kFreeCapacity;

  fixture.manager.records.begin = fixture.records;
  fixture.manager.records.end = fixture.records + spec.record_size;
  fixture.manager.records.capacity = fixture.records + kMapCapacity;

  fixture.manager.live_records = spec.live_records;
  fixture.manager.max_records = spec.max_records;
  fixture.manager.next_fresh_handle = spec.next_fresh_handle;
  fixture.manager.unused_0x36 = static_cast<uint16_t>(0x9d9d);

  for (int i = 0; i != spec.free_count; ++i)
    fixture.free_list[i] = spec.free_values[i];

  const int16_t slot = static_cast<int16_t>(spec.live_records);
  if (slot >= 0 && slot < kMapCapacity) {
    fixture.records[slot].pool_offset = spec.dest_offset;
    fixture.records[slot].reference_count = spec.dest_refcount;
  }
}

static intptr_t pointer_offset(const void* pointer,
                               const ManagerFixture& fixture) {
  return reinterpret_cast<const unsigned char*>(pointer) -
         reinterpret_cast<const unsigned char*>(&fixture);
}

static bool vectors_equivalent(const ResourceVector16& left,
                               const ResourceVector16& right,
                               const ManagerFixture& left_fixture,
                               const ManagerFixture& right_fixture) {
  return pointer_offset(left.begin, left_fixture) ==
             pointer_offset(right.begin, right_fixture) &&
         pointer_offset(left.end, left_fixture) ==
             pointer_offset(right.end, right_fixture) &&
         pointer_offset(left.capacity, left_fixture) ==
             pointer_offset(right.capacity, right_fixture);
}

static bool records_vector_equivalent(const ResourceVector8& left,
                                      const ResourceVector8& right,
                                      const ManagerFixture& left_fixture,
                                      const ManagerFixture& right_fixture) {
  return pointer_offset(left.begin, left_fixture) ==
             pointer_offset(right.begin, right_fixture) &&
         pointer_offset(left.end, left_fixture) ==
             pointer_offset(right.end, right_fixture) &&
         pointer_offset(left.capacity, left_fixture) ==
             pointer_offset(right.capacity, right_fixture);
}

static bool fixtures_equivalent(const ManagerFixture& left,
                                const ManagerFixture& right) {
  if (!vectors_equivalent(left.manager.handle_to_slot,
                          right.manager.handle_to_slot, left, right))
    return false;
  if (!vectors_equivalent(left.manager.slot_to_handle,
                          right.manager.slot_to_handle, left, right))
    return false;
  if (!vectors_equivalent(left.manager.free_handles,
                          right.manager.free_handles, left, right))
    return false;
  if (!records_vector_equivalent(left.manager.records, right.manager.records,
                                 left, right))
    return false;

  if (!bytes_equal(reinterpret_cast<const unsigned char*>(&left.manager) + 0x30,
                   reinterpret_cast<const unsigned char*>(&right.manager) + 0x30,
                   sizeof(ResourceManager) - 0x30))
    return false;

  if (!words_equal(left.handle_map, right.handle_map, kMapCapacity)) return false;
  if (!words_equal(left.slot_map, right.slot_map, kMapCapacity)) return false;
  if (!words_equal(left.free_list, right.free_list, kFreeCapacity)) return false;
  if (!records_equal(left.records, right.records, kMapCapacity)) return false;
  if (!bytes_equal(left.tail, right.tail, sizeof(left.tail))) return false;
  return true;
}

static void resize16_expected(ResourceVector16& vector, int32_t new_size,
                              int16_t fill_value) {
  const int old_size = vector16_count(vector);
  if (new_size > old_size) {
    for (int i = old_size; i != new_size; ++i) vector.begin[i] = fill_value;
  }
  vector.end = vector.begin + new_size;
}

static void resize8_expected(ResourceVector8& vector, int32_t new_size) {
  const int old_size = record_count(vector);
  if (new_size > old_size) {
    for (int i = old_size; i != new_size; ++i) {
      vector.begin[i].pool_offset = 0;
      vector.begin[i].reference_count = 0;
    }
  }
  vector.end = vector.begin + new_size;
}

// Direct-path specification: source address is the destination record, so the
// original skips the release/allocate block entirely.
static void apply_direct_expected(ManagerFixture& fixture,
                                  const CaseSpec& spec) {
  const int16_t slot = static_cast<int16_t>(spec.live_records);
  const uint16_t new_count =
      static_cast<uint16_t>(static_cast<uint32_t>(spec.live_records) + 1u);
  fixture.manager.live_records = new_count;
  if (static_cast<int16_t>(new_count) >
      static_cast<int16_t>(fixture.manager.max_records))
    fixture.manager.max_records = new_count;

  int32_t handle;
  if (spec.free_count > 0) {
    handle = fixture.free_list[spec.free_count - 1];
    fixture.manager.free_handles.end =
        fixture.free_list + spec.free_count - 1;
  } else {
    handle = static_cast<int16_t>(fixture.manager.next_fresh_handle);
    fixture.manager.next_fresh_handle = static_cast<uint16_t>(
        static_cast<uint32_t>(fixture.manager.next_fresh_handle) + 1u);
  }

  fixture.handle_map[handle] = slot;
  fixture.slot_map[static_cast<uint16_t>(slot)] = static_cast<int16_t>(handle);
}

// Dependency-path specification for the recovered implementation.
static void apply_dependency_expected(ManagerFixture& fixture,
                                      const CaseSpec& spec) {
  const int16_t slot = static_cast<int16_t>(spec.live_records);
  const uint16_t new_count =
      static_cast<uint16_t>(static_cast<uint32_t>(spec.live_records) + 1u);
  fixture.manager.live_records = new_count;
  if (static_cast<int16_t>(new_count) >
      static_cast<int16_t>(fixture.manager.max_records))
    fixture.manager.max_records = new_count;

  if (slot >= record_count(fixture.manager.records)) {
    const int32_t new_capacity = static_cast<int32_t>(rounded_growth(slot));
    resize8_expected(fixture.manager.records, new_capacity);
    resize16_expected(fixture.manager.slot_to_handle, new_capacity,
                      static_cast<int16_t>(-1));
  }

  ResourceRecord& destination =
      fixture.records[static_cast<uint16_t>(slot)];
  if (destination.pool_offset != 0) destination.pool_offset = 0;
  destination.pool_offset = spec.allocate_offset;
  destination.reference_count = spec.source_refcount;

  int32_t handle;
  if (spec.free_count > 0) {
    handle = fixture.free_list[spec.free_count - 1];
    fixture.manager.free_handles.end =
        fixture.free_list + spec.free_count - 1;
  } else {
    handle = static_cast<int16_t>(fixture.manager.next_fresh_handle);
    fixture.manager.next_fresh_handle = static_cast<uint16_t>(
        static_cast<uint32_t>(fixture.manager.next_fresh_handle) + 1u);
    if (!(handle < vector16_count(fixture.manager.handle_to_slot))) {
      const int32_t new_capacity = static_cast<int32_t>(rounded_growth(handle));
      resize16_expected(fixture.manager.handle_to_slot, new_capacity,
                        static_cast<int16_t>(-1));
    }
  }

  fixture.handle_map[handle] = slot;
  fixture.slot_map[static_cast<uint16_t>(slot)] = static_cast<int16_t>(handle);
}

// ---------------------------------------------------------------------------
// Direct differential cases against the accepted original reference.
// ---------------------------------------------------------------------------
static int run_direct_case(const CaseSpec& spec, int failure_base) {
  ManagerFixture& original_fixture = g_original_fixture;
  ManagerFixture& recovered_fixture = g_recovered_fixture;
  ManagerFixture& expected_fixture = g_expected_fixture;

  build_fixture(original_fixture, spec);
  build_fixture(recovered_fixture, spec);
  build_fixture(expected_fixture, spec);
  apply_direct_expected(expected_fixture, spec);

  const int16_t slot = static_cast<int16_t>(spec.live_records);
  reset_hooks();

  const int32_t original_result = original_resource_manager_insert(
      &original_fixture.manager, &original_fixture.records[slot]);
  const int32_t recovered_result =
      recovered_fixture.manager.insert(&recovered_fixture.records[slot]);

  if (hook_record_resize_calls != 0 || hook_u16_resize_calls != 0 ||
      hook_release_calls != 0 || hook_allocate_calls != 0)
    return failure_base + 1;

  int32_t expected_handle;
  if (spec.free_count > 0)
    expected_handle = spec.free_values[spec.free_count - 1];
  else
    expected_handle = static_cast<int16_t>(spec.next_fresh_handle);

  if (original_result != expected_handle) return failure_base + 2;
  if (recovered_result != expected_handle) return failure_base + 3;
  if (!fixtures_equivalent(original_fixture, expected_fixture))
    return failure_base + 4;
  if (!fixtures_equivalent(recovered_fixture, expected_fixture))
    return failure_base + 5;
  return 0;
}

static int test_direct_cases() {
  CaseSpec cases[7];
  for (unsigned i = 0; i != 7; ++i) cases[i] = CaseSpec();

  // slot 0, fresh handle 0, high-water update.
  cases[0].live_records = 0;
  cases[0].max_records = 0;
  cases[0].next_fresh_handle = 0;
  cases[0].record_size = 8;
  cases[0].slot_map_size = 8;
  cases[0].handle_map_size = 8;
  cases[0].free_count = 0;
  cases[0].dest_offset = 0x12345678;
  cases[0].dest_refcount = 0x9abcdef0u;
  cases[0].self_source = true;

  // Free-handle stack pop, no high-water change.
  cases[1].live_records = 5;
  cases[1].max_records = 100;
  cases[1].next_fresh_handle = 0x1234;
  cases[1].record_size = 32;
  cases[1].slot_map_size = 32;
  cases[1].handle_map_size = 32;
  cases[1].free_count = 3;
  cases[1].free_values[0] = 10;
  cases[1].free_values[1] = 11;
  cases[1].free_values[2] = 12;
  cases[1].dest_offset = static_cast<int32_t>(0xdeadbeefu);
  cases[1].dest_refcount = 0x11223344u;
  cases[1].self_source = true;

  // Fresh handle path and high-water update.
  cases[2].live_records = 16;
  cases[2].max_records = 16;
  cases[2].next_fresh_handle = 7;
  cases[2].record_size = 64;
  cases[2].slot_map_size = 64;
  cases[2].handle_map_size = 64;
  cases[2].free_count = 0;
  cases[2].dest_offset = 0;
  cases[2].dest_refcount = 0xffffffffu;
  cases[2].self_source = true;

  // Fresh handle exactly one below the handle-map size: no resize.
  cases[3].live_records = 63;
  cases[3].max_records = 63;
  cases[3].next_fresh_handle = 63;
  cases[3].record_size = 128;
  cases[3].slot_map_size = 128;
  cases[3].handle_map_size = 64;
  cases[3].free_count = 0;
  cases[3].dest_offset = 0x01020304;
  cases[3].dest_refcount = 0x05060708u;
  cases[3].self_source = true;

  // Largest positive 16-bit high-water transition.
  cases[4].live_records = 0x7ffe;
  cases[4].max_records = 0;
  cases[4].next_fresh_handle = 0;
  cases[4].record_size = 0x7fff;
  cases[4].slot_map_size = 0x7fff;
  cases[4].handle_map_size = 8;
  cases[4].free_count = 0;
  cases[4].dest_offset = 0;
  cases[4].dest_refcount = 0x11111111u;
  cases[4].self_source = true;

  // 16-bit rollover: new count 0x8000 is negative when compared signed, so the
  // original high-water mark stays at 0x7fff.
  cases[5].live_records = 0x7fff;
  cases[5].max_records = 0x7fff;
  cases[5].next_fresh_handle = 0xffff;
  cases[5].record_size = 0x8000;
  cases[5].slot_map_size = 0x8000;
  cases[5].handle_map_size = 8;
  cases[5].free_count = 1;
  cases[5].free_values[0] = 3;
  cases[5].dest_offset = 0;
  cases[5].dest_refcount = 0x22222222u;
  cases[5].self_source = true;

  // A nonempty free stack leaves the fresh counter untouched.
  cases[6].live_records = 2;
  cases[6].max_records = 3;
  cases[6].next_fresh_handle = 0xffff;
  cases[6].record_size = 16;
  cases[6].slot_map_size = 16;
  cases[6].handle_map_size = 8;
  cases[6].free_count = 1;
  cases[6].free_values[0] = 4;
  cases[6].dest_offset = static_cast<int32_t>(0xabcdef01u);
  cases[6].dest_refcount = 0x33333333u;
  cases[6].self_source = true;

  for (unsigned i = 0; i != 7; ++i) {
    const int result = run_direct_case(cases[i], 100 + static_cast<int>(i) * 10);
    if (result != 0) return result;
  }
  return 0;
}

// ---------------------------------------------------------------------------
// Dependency-path checks for the recovered implementation.
// ---------------------------------------------------------------------------
static int check_dependency_hooks(const ManagerFixture& fixture,
                                  const CaseSpec& spec, int failure_base) {
  const int16_t slot = static_cast<int16_t>(spec.live_records);

  const ResourceVector16* expected_u16_vectors[2];
  int32_t expected_u16_sizes[2];
  int expected_u16_count = 0;

  if (slot >= spec.record_size) {
    expected_u16_vectors[expected_u16_count] =
        &fixture.manager.slot_to_handle;
    expected_u16_sizes[expected_u16_count] =
        static_cast<int32_t>(rounded_growth(slot));
    ++expected_u16_count;

    if (hook_record_resize_calls != 1) return failure_base + 1;
    if (hook_record_vector != &fixture.manager.records) return failure_base + 2;
    if (hook_record_new_size !=
        static_cast<int32_t>(rounded_growth(slot)))
      return failure_base + 3;
  } else {
    if (hook_record_resize_calls != 0) return failure_base + 4;
  }

  if (spec.free_count == 0) {
    const int32_t fresh_handle =
        static_cast<int16_t>(spec.next_fresh_handle);
    if (!(fresh_handle < spec.handle_map_size)) {
      expected_u16_vectors[expected_u16_count] =
          &fixture.manager.handle_to_slot;
      expected_u16_sizes[expected_u16_count] =
          static_cast<int32_t>(rounded_growth(fresh_handle));
      ++expected_u16_count;
    }
  }

  if (hook_u16_resize_calls != expected_u16_count) return failure_base + 5;
  for (int i = 0; i != expected_u16_count; ++i) {
    if (hook_u16_vectors[i] != expected_u16_vectors[i])
      return failure_base + 6;
    if (hook_u16_sizes[i] != expected_u16_sizes[i]) return failure_base + 7;
    if (hook_u16_fills[i] != static_cast<int16_t>(-1))
      return failure_base + 8;
  }

  const int expected_release =
      (spec.dest_offset != 0 && slot < spec.record_size) ? 1 : 0;
  if (hook_release_calls != expected_release) return failure_base + 9;
  if (expected_release != 0 &&
      hook_release_slot != &fixture.records[static_cast<uint16_t>(slot)])
    return failure_base + 10;

  if (hook_allocate_calls != 1) return failure_base + 11;
  if (hook_allocate_slot != &fixture.records[static_cast<uint16_t>(slot)])
    return failure_base + 12;
  const uintptr_t expected_text =
      reinterpret_cast<uintptr_t>(test_arena) + 4u +
      static_cast<uintptr_t>(static_cast<uint32_t>(spec.source_offset));
  if (reinterpret_cast<uintptr_t>(hook_allocate_text) != expected_text)
    return failure_base + 13;
  return 0;
}

static int run_dependency_case(const CaseSpec& spec, int failure_base) {
  ManagerFixture& recovered_fixture = g_recovered_fixture;
  ManagerFixture& expected_fixture = g_expected_fixture;
  build_fixture(recovered_fixture, spec);
  build_fixture(expected_fixture, spec);
  apply_dependency_expected(expected_fixture, spec);

  ResourceRecord source;
  source.pool_offset = spec.source_offset;
  source.reference_count = spec.source_refcount;

  reset_hooks();
  hook_allocate_new_offset = spec.allocate_offset;

  const int32_t result = recovered_fixture.manager.insert(&source);

  int32_t expected_handle;
  if (spec.free_count > 0)
    expected_handle = spec.free_values[spec.free_count - 1];
  else
    expected_handle = static_cast<int16_t>(spec.next_fresh_handle);

  if (result != expected_handle) return failure_base + 20;
  if (!fixtures_equivalent(recovered_fixture, expected_fixture))
    return failure_base + 21;

  const int hook_result =
      check_dependency_hooks(recovered_fixture, spec, failure_base + 30);
  if (hook_result != 0) return hook_result;
  return 0;
}

static int test_dependency_cases() {
  CaseSpec cases[5];
  for (unsigned i = 0; i != 5; ++i) cases[i] = CaseSpec();

  // Non-growth copy with an existing pool allocation released, free-handle pop.
  cases[0].live_records = 2;
  cases[0].max_records = 2;
  cases[0].next_fresh_handle = 0x1234;
  cases[0].record_size = 8;
  cases[0].slot_map_size = 8;
  cases[0].handle_map_size = 16;
  cases[0].free_count = 1;
  cases[0].free_values[0] = 9;
  cases[0].dest_offset = 0x100;
  cases[0].dest_refcount = 0xaaaa0001u;
  cases[0].source_offset = 0x20;
  cases[0].source_refcount = 0xbbbb0002u;
  cases[0].allocate_offset = 0x300;
  cases[0].self_source = false;

  // Zero destination offset: no release, fresh handle with no map growth.
  cases[1].live_records = 4;
  cases[1].max_records = 4;
  cases[1].next_fresh_handle = 7;
  cases[1].record_size = 16;
  cases[1].slot_map_size = 16;
  cases[1].handle_map_size = 16;
  cases[1].free_count = 0;
  cases[1].dest_offset = 0;
  cases[1].dest_refcount = 0;
  cases[1].source_offset = 0x30;
  cases[1].source_refcount = 0xcccc0003u;
  cases[1].allocate_offset = 0x400;
  cases[1].self_source = false;

  // Record-vector growth to round_up(16+8,8)=24 and slot-map resize.
  cases[2].live_records = 16;
  cases[2].max_records = 0;
  cases[2].next_fresh_handle = 0;
  cases[2].record_size = 16;
  cases[2].slot_map_size = 16;
  cases[2].handle_map_size = 8;
  cases[2].free_count = 2;
  cases[2].free_values[0] = 2;
  cases[2].free_values[1] = 6;
  cases[2].dest_offset = 0;
  cases[2].dest_refcount = 0;
  cases[2].source_offset = 0x40;
  cases[2].source_refcount = 0xdddd0004u;
  cases[2].allocate_offset = 0x500;
  cases[2].self_source = false;

  // Fresh handle at the map boundary grows handle_to_slot to 16.
  cases[3].live_records = 3;
  cases[3].max_records = 0;
  cases[3].next_fresh_handle = 8;
  cases[3].record_size = 8;
  cases[3].slot_map_size = 8;
  cases[3].handle_map_size = 8;
  cases[3].free_count = 0;
  cases[3].dest_offset = 0;
  cases[3].dest_refcount = 0;
  cases[3].source_offset = 0x50;
  cases[3].source_refcount = 0xeeee0005u;
  cases[3].allocate_offset = 0x600;
  cases[3].self_source = false;

  // A nonempty free stack bypasses fresh-handle map growth even with a huge
  // fresh counter.
  cases[4].live_records = 1;
  cases[4].max_records = 1;
  cases[4].next_fresh_handle = 0xffff;
  cases[4].record_size = 8;
  cases[4].slot_map_size = 8;
  cases[4].handle_map_size = 8;
  cases[4].free_count = 1;
  cases[4].free_values[0] = 5;
  cases[4].dest_offset = 0x200;
  cases[4].dest_refcount = 0x99990006u;
  cases[4].source_offset = 0x60;
  cases[4].source_refcount = 0x77770007u;
  cases[4].allocate_offset = 0x700;
  cases[4].self_source = false;

  for (unsigned i = 0; i != 5; ++i) {
    const int result = run_dependency_case(
        cases[i], 300 + static_cast<int>(i) * 50);
    if (result != 0) return result;
  }
  return 0;
}


// ---------------------------------------------------------------------------
// Deterministic randomized direct differential cases.
// ---------------------------------------------------------------------------
static uint32_t random_state = 0x9e3779b9u;

static uint32_t next_random() {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state;
}

static int test_randomized_direct() {
  for (int iteration = 0; iteration != 64; ++iteration) {
    CaseSpec spec;
    for (unsigned i = 0; i != sizeof(spec); ++i)
      reinterpret_cast<unsigned char*>(&spec)[i] = 0;

    const uint32_t word = next_random();
    spec.live_records = static_cast<uint16_t>(word & 63u);
    spec.max_records = static_cast<uint16_t>((word >> 16) & 0xffffu);
    spec.next_fresh_handle = static_cast<uint16_t>((word >> 4) & 63u);
    spec.record_size = static_cast<int32_t>(spec.live_records) + 1 +
                       static_cast<int32_t>((word >> 8) & 15u);
    spec.slot_map_size = spec.record_size;
    spec.handle_map_size = 64;
    spec.free_count = static_cast<int32_t>((word >> 9) & 3u);
    for (int i = 0; i != 4; ++i)
      spec.free_values[i] =
          static_cast<int16_t>((word >> (12 + i * 5)) & 63u);
    spec.dest_offset = static_cast<int32_t>(
        word * 0x10203040u + static_cast<uint32_t>(iteration));
    spec.dest_refcount =
        word ^ (0xa5a50000u + static_cast<uint32_t>(iteration));
    spec.source_offset = spec.dest_offset;
    spec.source_refcount = spec.dest_refcount;
    spec.allocate_offset = 0;
    spec.self_source = true;

    const int result =
        run_direct_case(spec, 700 + iteration * 10);
    if (result != 0) return result;
  }
  return 0;
}

extern "C" int test_main() {
  const int direct = test_direct_cases();
  if (direct != 0) {
    print("FAIL: direct original differential case\n");
    return direct;
  }

  const int randomized = test_randomized_direct();
  if (randomized != 0) {
    print("FAIL: randomized direct original differential case\n");
    return randomized;
  }

  const int dependency = test_dependency_cases();
  if (dependency != 0) {
    print("FAIL: recovered dependency-path case\n");
    return dependency;
  }

  print("PASS: 7 fixed plus 64 randomized direct original "
        "resource-manager-insert comparisons, and 5 recovered growth/copy "
        "dependency-path checks\n");
  return 0;
}

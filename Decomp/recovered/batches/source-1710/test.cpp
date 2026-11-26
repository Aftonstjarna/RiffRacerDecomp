#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

using riff_recovered::NarrowString32;
using riff_recovered::ResourceManager32;
using riff_recovered::ResourceNameHandle;
using riff_recovered::ResourceRecord32;

extern "C" {
void test_write(const char*, unsigned);
int test_install_fs(void*);
unsigned test_get_fs_head();
int test_main();

// Original references assembled from the accepted registry and linked at their
// original virtual addresses by the trusted test stage.  The first argument is
// the original this pointer; the routine is thiscall and pops one stack slot.
ResourceNameHandle* RIFF_RECOVERED_THISCALL
original_worker_resource_name_handle_construct(ResourceNameHandle*, const char*);

// The original accesses the security cookie at VA 0xbaabc0 and calls the
// accepted cookie-check reference at 0x8f8958.
unsigned riff_recovered_test_cookie
    __attribute__((section(".oracle_cookie"), used, aligned(4))) = 0x6f5e4d3cu;
}

// ---------------------------------------------------------------------------
// Freestanding test support (no 32-bit C/C++ runtime is linked).
// ---------------------------------------------------------------------------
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

static unsigned string_length(const char* text) {
  unsigned n = 0;
  while (text[n] != '\0') ++n;
  return n;
}

static void copy_string(char* destination, const char* source) {
  while ((*destination++ = *source++) != '\0') {
  }
}

static void copy_bytes(void* destination, const void* source, unsigned count) {
  memcpy(destination, source, count);
}

static bool equal_bytes(const void* left, const void* right, unsigned count) {
  const unsigned char* a = static_cast<const unsigned char*>(left);
  const unsigned char* b = static_cast<const unsigned char*>(right);
  for (unsigned i = 0; i != count; ++i)
    if (a[i] != b[i]) return false;
  return true;
}

static void print(const char* text) {
  test_write(text, string_length(text));
}


// ---------------------------------------------------------------------------
// Test-owned resource manager state.
// ---------------------------------------------------------------------------
static int16_t map_region[65536 + 32];
static ResourceRecord32 record_region[96];
static int16_t* const map = map_region + 16;
static ResourceRecord32* const records = record_region + 16;
static ResourceManager32 manager;

static int16_t map_before[65536 + 32];
static ResourceRecord32 records_before[96];
static ResourceManager32 manager_before;
static ResourceRecord32 records_expected[96];

static uint32_t fs_backing[8] = {
    0x5a5a1234u, 0x11111111u, 0x22222222u, 0x33333333u,
    0x44444444u, 0x55555555u, 0x66666666u, 0x77777777u};

// ---------------------------------------------------------------------------
// Dependency callbacks used by the recovered implementation.  They model the
// documented helper contracts; they are not accepted original references.
// ---------------------------------------------------------------------------
struct NormalizePlan {
  bool forced;
  uint32_t size;
  uint32_t capacity;
  void* pointer;
};

static NormalizePlan plan;
static unsigned char heap_pool[65536];
static unsigned heap_used;
static char forced_heap_text[512];
static void* last_heap_pointer;

static int32_t lookup_result;
static int32_t insert_result;
static int normalize_calls;
static int lookup_calls;
static int insert_calls;
static int manager_calls;
static int release_calls;
static const char* normalize_name_argument;
static char lookup_text[512];
static char insert_text[512];
static char normalized_text[512];
static void* last_release_pointer;
static uint32_t release_probe_value;
static bool release_probe_valid;
static uintptr_t release_probe_address;
static bool manager_seen_valid;
static int32_t manager_seen_index;
static ResourceNameHandle* active_handle;

static char events[64];
static unsigned event_count;
static bool event_overflow;

static void record_event(char event) {
  if (event_count == sizeof(events)) {
    event_overflow = true;
    return;
  }
  events[event_count++] = event;
}

static void* heap_allocate(unsigned bytes) {
  const unsigned aligned = (heap_used + 7u) & ~7u;
  if (aligned + bytes > sizeof(heap_pool)) return 0;
  void* result = heap_pool + aligned;
  heap_used = aligned + bytes;
  return result;
}

extern "C" void riff_recovered_resource_name_normalize(NarrowString32* output,
                                                       const char* name) {
  ++normalize_calls;
  record_event('N');
  normalize_name_argument = name;

  const unsigned length = string_length(name);
  for (unsigned i = 0; i != length; ++i) {
    char c = name[i];
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    normalized_text[i] = c;
  }
  normalized_text[length] = '\0';

  if (plan.forced) {
    output->length = plan.size;
    output->capacity = plan.capacity;
    if (plan.capacity >= 16) {
      char* const target = static_cast<char*>(plan.pointer);
      copy_string(target, normalized_text);
      *reinterpret_cast<void**>(output->storage) = plan.pointer;
      last_heap_pointer = plan.pointer;
    } else {
      copy_string(output->storage, normalized_text);
    }
  } else if (length < 16) {
    copy_string(output->storage, normalized_text);
    output->length = length;
    output->capacity = 15;
    last_heap_pointer = 0;
  } else {
    char* const target = static_cast<char*>(heap_allocate(length + 1u));
    copy_string(target, normalized_text);
    *reinterpret_cast<void**>(output->storage) = target;
    output->length = length;
    output->capacity = length;
    last_heap_pointer = target;
  }

  // Record exactly the byte string selected by the original c_str rule.
  copy_string(normalized_text, output->c_str());
}

extern "C" int32_t riff_recovered_resource_name_lookup(
    const char* normalized_name) {
  ++lookup_calls;
  record_event('L');
  copy_string(lookup_text, normalized_name);
  return lookup_result;
}

extern "C" int32_t riff_recovered_resource_name_insert(
    const char* normalized_name) {
  ++insert_calls;
  record_event('I');
  copy_string(insert_text, normalized_name);
  return insert_result;
}

extern "C" ResourceManager32* riff_recovered_resource_manager_get() {
  ++manager_calls;
  record_event('M');
  if (active_handle != 0) {
    manager_seen_valid = true;
    manager_seen_index = active_handle->index;
  }
  return &manager;
}

extern "C" void riff_recovered_release_temporary(void* heap_pointer) {
  ++release_calls;
  record_event('R');
  last_release_pointer = heap_pointer;
  if (release_probe_valid) {
    release_probe_value =
        *reinterpret_cast<uint32_t*>(release_probe_address);
  }
}

// ---------------------------------------------------------------------------
// State setup and inspection helpers.
// ---------------------------------------------------------------------------
static void reset_store() {
  normalize_calls = lookup_calls = insert_calls = manager_calls = 0;
  release_calls = 0;
  normalize_name_argument = 0;
  lookup_text[0] = insert_text[0] = normalized_text[0] = '\0';
  lookup_result = -1;
  insert_result = 0;
  last_release_pointer = 0;
  release_probe_value = 0;
  release_probe_valid = false;
  release_probe_address = 0;
  manager_seen_valid = false;
  manager_seen_index = 0;
  active_handle = 0;

  plan.forced = false;
  plan.size = 0;
  plan.capacity = 15;
  plan.pointer = 0;
  heap_used = 0;
  last_heap_pointer = 0;

  event_count = 0;
  event_overflow = false;

  for (unsigned i = 0; i != sizeof(map_region) / sizeof(map_region[0]); ++i)
    map_region[i] = static_cast<int16_t>(0x7777);

  memset(record_region, 0x3c, sizeof(record_region));
  // Entries at -4..+34 are valid test records, including the small negative
  // indices reached by sign-extended int16 map entries.
  for (int i = 12; i != 51; ++i) {
    record_region[i].pool_offset = static_cast<int32_t>(0x50000000u + i);
    record_region[i].reference_count = 0x100u + static_cast<uint32_t>(i);
  }

  memset(&manager, 0xa5, sizeof(manager));
  manager.index_map = map;
  manager.records = records;
}

static void snapshot_state() {
  copy_bytes(map_before, map_region, sizeof(map_region));
  copy_bytes(records_before, record_region, sizeof(record_region));
  copy_bytes(&manager_before, &manager, sizeof(manager));
  copy_bytes(records_expected, record_region, sizeof(record_region));
}

static uintptr_t record_base_address(int32_t slot) {
  return reinterpret_cast<uintptr_t>(records) +
      static_cast<uint32_t>(slot) * 8u;
}

static int32_t mapped_slot(int32_t handle) {
  const uintptr_t address = reinterpret_cast<uintptr_t>(map) +
      static_cast<uint32_t>(handle) * 2u;
  return static_cast<int16_t>(*reinterpret_cast<const int16_t*>(address));
}

static void expect_record_increment(int32_t slot) {
  const uintptr_t actual_address = record_base_address(slot) + 4u;
  const unsigned offset = static_cast<unsigned>(
      actual_address - reinterpret_cast<uintptr_t>(record_region));
  uint32_t value;
  copy_bytes(&value, reinterpret_cast<unsigned char*>(records_expected) + offset,
             4);
  ++value;
  copy_bytes(reinterpret_cast<unsigned char*>(records_expected) + offset, &value,
             4);
}

static uint32_t actual_record_refcount(int32_t slot) {
  return *reinterpret_cast<uint32_t*>(record_base_address(slot) + 4u);
}

static bool state_unchanged_except_expected() {
  return equal_bytes(map_region, map_before, sizeof(map_region)) &&
      equal_bytes(record_region, records_expected, sizeof(record_region)) &&
      equal_bytes(&manager, &manager_before, sizeof(manager));
}

struct HandleFixture {
  uint32_t before;
  ResourceNameHandle handle;
  uint32_t after;
};

static_assert(offsetof(HandleFixture, handle) == 4, "handle fixture offset");
static_assert(sizeof(HandleFixture) == 12, "handle fixture size");

static HandleFixture make_fixture(uint32_t seed) {
  HandleFixture fixture;
  fixture.before = 0xabcdef01u ^ seed;
  fixture.handle.index = static_cast<int32_t>(0x13572468u ^ seed);
  fixture.after = 0xfedcba98u ^ seed;
  return fixture;
}

static bool fixture_untouched(const HandleFixture& fixture, uint32_t seed) {
  return fixture.before == (0xabcdef01u ^ seed) &&
      fixture.after == (0xfedcba98u ^ seed);
}

static bool install_fs_fixture(uint32_t head_value) {
  fs_backing[0] = head_value;
  if (test_install_fs(fs_backing) != 0) return false;
  if (test_get_fs_head() != head_value) return false;
  return true;
}

static bool fs_restored(uint32_t head_value) {
  if (test_get_fs_head() != head_value) return false;
  for (unsigned i = 1; i != 8; ++i) {
    const uint32_t expected = 0x11111111u * i;
    if (fs_backing[i] != expected) return false;
  }
  return true;
}

static bool events_are(const char* expected) {
  const unsigned expected_count = string_length(expected);
  if (event_overflow || event_count != expected_count) return false;
  for (unsigned i = 0; i != expected_count; ++i)
    if (events[i] != expected[i]) return false;
  return true;
}

// ---------------------------------------------------------------------------
// Differential null/empty checks against the original reference.
// ---------------------------------------------------------------------------
static int test_null_and_empty_paths() {
  char empty_with_tail[8] = {0, 'X', 'Y', 'Z', 0, 0, 0, 0};
  const char* const names[3] = {0, "", empty_with_tail};

  for (unsigned i = 0; i != 3; ++i) {
    const uint32_t seed = 0x100u + i;
    HandleFixture expected = make_fixture(seed);
    HandleFixture actual = make_fixture(seed);

    reset_store();
    snapshot_state();
    const uint32_t head = 0x71000000u + i;
    if (!install_fs_fixture(head)) return 10;
    active_handle = &expected.handle;
    ResourceNameHandle* returned =
        original_worker_resource_name_handle_construct(&expected.handle, names[i]);
    if (returned != &expected.handle) return 11;
    if (!fs_restored(head)) return 12;
    if (expected.handle.index != -1) return 13;
    if (!fixture_untouched(expected, seed)) return 14;
    if (normalize_calls != 0 || lookup_calls != 0 || insert_calls != 0 ||
        manager_calls != 0 || release_calls != 0)
      return 15;
    if (!state_unchanged_except_expected()) return 16;

    reset_store();
    snapshot_state();
    if (!install_fs_fixture(head)) return 17;
    active_handle = &actual.handle;
    returned = actual.handle.construct(names[i]);
    if (returned != &actual.handle) return 18;
    if (!fs_restored(head)) return 19;
    if (actual.handle.index != expected.handle.index) return 20;
    if (!fixture_untouched(actual, seed)) return 21;
    if (normalize_calls != 0 || lookup_calls != 0 || insert_calls != 0 ||
        manager_calls != 0 || release_calls != 0)
      return 22;
    if (!state_unchanged_except_expected()) return 23;
    if (event_count != 0) return 24;
  }
  return 0;
}

// ---------------------------------------------------------------------------
// Nonempty checks driven through the documented dependency contracts.
// ---------------------------------------------------------------------------
static int test_lookup_hits() {
  struct HitCase {
    int32_t lookup_handle;
    int32_t slot;
    uint32_t initial_refcount;
  };
  const HitCase cases[4] = {
      {0, 0, 41u},
      {1, 3, 0u},
      {7, -1, 77u},
      {0x7fff, 4, 0xffffffffu},
  };

  for (unsigned i = 0; i != 4; ++i) {
    const HitCase& current = cases[i];
    const uint32_t seed = 0x200u + i;
    HandleFixture fixture = make_fixture(seed);
    reset_store();
    lookup_result = current.lookup_handle;
    insert_result = -12345;
    map[current.lookup_handle] = static_cast<int16_t>(current.slot);
    records[current.slot].reference_count = current.initial_refcount;
    records[current.slot].pool_offset = static_cast<int32_t>(0x61000000u + i);
    snapshot_state();

    const uint32_t head = 0x72000000u + i;
    if (!install_fs_fixture(head)) return 30;
    active_handle = &fixture.handle;
    ResourceNameHandle* returned = fixture.handle.construct("AbC\\Def");
    if (returned != &fixture.handle) return 31;
    if (!fs_restored(head)) return 32;

    if (fixture.handle.index != current.lookup_handle) return 33;
    if (!fixture_untouched(fixture, seed)) return 34;
    if (!events_are("NLM")) return 35;
    if (normalize_calls != 1 || lookup_calls != 1 || insert_calls != 0 ||
        manager_calls != 1 || release_calls != 0)
      return 36;
    if (!manager_seen_valid || manager_seen_index != current.lookup_handle)
      return 37;
    if (string_length(lookup_text) != 7) return 38;
    const char expected_text[] = "abc\\def";
    if (!equal_bytes(lookup_text, expected_text, sizeof(expected_text)))
      return 39;
    if (normalize_name_argument == 0) return 40;
    if (!equal_bytes(normalize_name_argument, "AbC\\Def", 8)) return 41;

    const uint32_t expected_refcount = current.initial_refcount + 1u;
    if (actual_record_refcount(current.slot) != expected_refcount) return 42;
    expect_record_increment(current.slot);
    if (!state_unchanged_except_expected()) return 43;
  }
  return 0;
}

static int test_insert_heap_cleanup() {
  const uint32_t seed = 0x300u;
  HandleFixture fixture = make_fixture(seed);
  const char* const long_name =
      "LONG_RESOURCE_NAME_ABCDEFGHIJKLMNOPQRSTUVWXYZ";
  reset_store();
  lookup_result = -1;
  insert_result = 5;
  map[5] = 2;
  records[2].reference_count = 7u;
  records[2].pool_offset = 0x62000000;
  snapshot_state();
  release_probe_address = record_base_address(2) + 4u;
  release_probe_valid = true;

  const uint32_t head = 0x73000000u;
  if (!install_fs_fixture(head)) return 50;
  active_handle = &fixture.handle;
  ResourceNameHandle* returned = fixture.handle.construct(long_name);
  if (returned != &fixture.handle) return 51;
  if (!fs_restored(head)) return 52;

  if (fixture.handle.index != 5) return 53;
  if (!fixture_untouched(fixture, seed)) return 54;
  if (!events_are("NLIMR")) return 55;
  if (normalize_calls != 1 || lookup_calls != 1 || insert_calls != 1 ||
      manager_calls != 1 || release_calls != 1)
    return 56;
  if (last_release_pointer == 0 || last_release_pointer != last_heap_pointer)
    return 57;
  if (!manager_seen_valid || manager_seen_index != 5) return 58;
  if (release_probe_value != 8u) return 59;  // cleanup follows the increment
  if (actual_record_refcount(2) != 8u) return 60;
  if (lookup_text[0] == '\0' || insert_text[0] == '\0') return 61;
  if (!equal_bytes(lookup_text, insert_text,
                   string_length(lookup_text) + 1))
    return 62;
  if (string_length(lookup_text) < 16) return 63;
  expect_record_increment(2);
  if (!state_unchanged_except_expected()) return 64;
  return 0;
}

static int test_negative_results_and_signed_slots() {
  // A negative lookup result falls through to insertion; a negative insertion
  // result is stored as-is and still indexes the map with 32-bit arithmetic.
  {
    const uint32_t seed = 0x400u;
    HandleFixture fixture = make_fixture(seed);
    reset_store();
    lookup_result = -2;
    insert_result = -1;
    map[-2] = 1;
    map[-1] = 1;
    records[1].reference_count = 3u;
    snapshot_state();

    const uint32_t head = 0x74000000u;
    if (!install_fs_fixture(head)) return 70;
    active_handle = &fixture.handle;
    if (fixture.handle.construct("x") != &fixture.handle) return 71;
    if (!fs_restored(head)) return 72;
    if (fixture.handle.index != -1) return 73;
    if (!fixture_untouched(fixture, seed)) return 74;
    if (!events_are("NLIM")) return 75;
    if (actual_record_refcount(1) != 4u) return 76;
    expect_record_increment(1);
    if (!state_unchanged_except_expected()) return 77;
  }

  // A sign-extended int16 map entry of -1 addresses the record immediately
  // before the vector base, matching movsx plus 8-byte stride arithmetic.
  {
    const uint32_t seed = 0x401u;
    HandleFixture fixture = make_fixture(seed);
    reset_store();
    lookup_result = 3;
    insert_result = -999;
    map[3] = -1;
    records[-1].reference_count = 77u;
    records[-1].pool_offset = 0x63000000;
    snapshot_state();

    const uint32_t head = 0x74000010u;
    if (!install_fs_fixture(head)) return 78;
    active_handle = &fixture.handle;
    if (fixture.handle.construct("signed") != &fixture.handle) return 79;
    if (!fs_restored(head)) return 80;
    if (fixture.handle.index != 3) return 81;
    if (!fixture_untouched(fixture, seed)) return 82;
    if (!events_are("NLM")) return 83;
    if (actual_record_refcount(-1) != 78u) return 84;
    expect_record_increment(-1);
    if (!state_unchanged_except_expected()) return 85;
  }

  // A large positive insertion result uses the full 32-bit handle for the map
  // read rather than truncating to 16 bits.
  {
    const uint32_t seed = 0x402u;
    HandleFixture fixture = make_fixture(seed);
    reset_store();
    lookup_result = -7;
    insert_result = 0x1234;
    map[0x1234] = 6;
    records[6].reference_count = 0x10u;
    snapshot_state();

    const uint32_t head = 0x74000020u;
    if (!install_fs_fixture(head)) return 86;
    active_handle = &fixture.handle;
    if (fixture.handle.construct("large") != &fixture.handle) return 87;
    if (!fs_restored(head)) return 88;
    if (fixture.handle.index != 0x1234) return 89;
    if (!fixture_untouched(fixture, seed)) return 90;
    if (!events_are("NLIM")) return 91;
    if (actual_record_refcount(6) != 0x11u) return 92;
    expect_record_increment(6);
    if (!state_unchanged_except_expected()) return 93;
  }
  return 0;
}

static int test_cstr_and_cleanup_boundary() {
  const char* const text = "boundary";
  // capacity == 16 selects the heap pointer and triggers cleanup.
  {
    const uint32_t seed = 0x500u;
    HandleFixture fixture = make_fixture(seed);
    reset_store();
    copy_string(forced_heap_text, text);
    plan.forced = true;
    plan.size = 8;
    plan.capacity = 16;
    plan.pointer = forced_heap_text;
    lookup_result = 2;
    map[2] = 1;
    records[1].reference_count = 9u;
    snapshot_state();

    const uint32_t head = 0x75000000u;
    if (!install_fs_fixture(head)) return 100;
    active_handle = &fixture.handle;
    if (fixture.handle.construct("BOUNDARY") != &fixture.handle) return 101;
    if (!fs_restored(head)) return 102;
    if (fixture.handle.index != 2) return 103;
    if (!events_are("NLMR")) return 104;
    if (release_calls != 1 || last_release_pointer != forced_heap_text)
      return 105;
    if (!equal_bytes(lookup_text, text, 9)) return 106;
    if (actual_record_refcount(1) != 10u) return 107;
    expect_record_increment(1);
    if (!state_unchanged_except_expected()) return 108;
    if (!fixture_untouched(fixture, seed)) return 109;
  }

  // capacity == 15 stays inline: the storage bytes are used and no cleanup
  // callback is made.
  {
    const uint32_t seed = 0x501u;
    HandleFixture fixture = make_fixture(seed);
    reset_store();
    plan.forced = true;
    plan.size = 8;
    plan.capacity = 15;
    plan.pointer = 0;
    lookup_result = 4;
    map[4] = 2;
    records[2].reference_count = 19u;
    snapshot_state();

    const uint32_t head = 0x75000010u;
    if (!install_fs_fixture(head)) return 110;
    active_handle = &fixture.handle;
    if (fixture.handle.construct("boundary") != &fixture.handle) return 111;
    if (!fs_restored(head)) return 112;
    if (fixture.handle.index != 4) return 113;
    if (!events_are("NLM")) return 114;
    if (release_calls != 0 || last_release_pointer != 0) return 115;
    if (!equal_bytes(lookup_text, text, 9)) return 116;
    if (actual_record_refcount(2) != 20u) return 117;
    expect_record_increment(2);
    if (!state_unchanged_except_expected()) return 118;
    if (!fixture_untouched(fixture, seed)) return 119;
  }
  return 0;
}

// ---------------------------------------------------------------------------
// Deterministic randomized specification comparison.
// ---------------------------------------------------------------------------
static uint32_t random_state = 0x91e10da5u;

static uint32_t random_word() {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state;
}

static int test_randomized_specification() {
  static const char* const names[4] = {
      "MixedCaseName", "A\\B\\C\\D\\E\\F\\G\\H\\I\\J", "x", "RESOURCE_0123456789"};
  for (unsigned iteration = 0; iteration != 1000; ++iteration) {
    reset_store();
    const uint32_t word = random_word();
    const unsigned name_kind = word & 3u;
    const bool null_name = ((word >> 2) & 15u) == 0;
    const bool empty_name = !null_name && ((word >> 6) & 15u) == 0;

    const char* name = 0;
    if (!null_name) name = empty_name ? "" : names[name_kind];

    static const int32_t lookup_choices[8] = {-5, -2, -1, 0, 1, 7, 0x7fff, 0x1234};
    static const int32_t insert_choices[7] = {-2, -1, 0, 3, 9, 0x8000, 0x1234};
    lookup_result = lookup_choices[(word >> 10) & 7u];
    insert_result = insert_choices[(word >> 13) % 7u];

    const int32_t seed = static_cast<int32_t>(iteration);
    HandleFixture fixture = make_fixture(static_cast<uint32_t>(seed));
    fixture.handle.index = static_cast<int32_t>(word ^ 0x2468ace0u);

    // Choose a response for every handle that may be used.
    map[lookup_result] = static_cast<int16_t>((word >> 16) % 13u - 4);
    map[insert_result] = static_cast<int16_t>((word >> 20) % 13u - 4);
    const int32_t slot = ((word >> 24) & 1u) != 0
        ? mapped_slot(lookup_result)
        : mapped_slot(insert_result);
    records[slot].reference_count = word;
    records[slot].pool_offset = static_cast<int32_t>(word ^ 0x77777777u);
    snapshot_state();

    const bool heap_form = ((word >> 5) & 1u) != 0;
    plan.forced = true;
    plan.size = 8;
    plan.capacity = heap_form ? 16u : 15u;
    plan.pointer = heap_form ? forced_heap_text : 0;
    if (heap_form) copy_string(forced_heap_text, "randomized");

    const uint32_t head = 0x76000000u + iteration;
    if (!install_fs_fixture(head)) return 120;
    active_handle = &fixture.handle;
    ResourceNameHandle* returned = fixture.handle.construct(name);
    if (returned != &fixture.handle) return 121;
    if (!fs_restored(head)) return 122;
    if (!fixture_untouched(fixture, static_cast<uint32_t>(seed))) return 123;

    if (name == 0 || name[0] == '\0') {
      if (fixture.handle.index != -1) return 124;
      if (event_count != 0 || normalize_calls != 0 || lookup_calls != 0 ||
          insert_calls != 0 || manager_calls != 0 || release_calls != 0)
        return 125;
      if (!state_unchanged_except_expected()) return 126;
      continue;
    }

    const int32_t resolved = lookup_result < 0 ? insert_result : lookup_result;
    if (fixture.handle.index != resolved) return 127;
    if (!manager_seen_valid || manager_seen_index != resolved) return 128;
    const int32_t expected_slot = mapped_slot(resolved);
    expect_record_increment(expected_slot);
    if (!state_unchanged_except_expected()) return 129;

    const char* expected_events = lookup_result < 0
        ? (heap_form ? "NLIMR" : "NLIM")
        : (heap_form ? "NLMR" : "NLM");
    if (!events_are(expected_events)) return 130;
    if (release_calls != (heap_form ? 1 : 0)) return 131;
    if (heap_form && last_release_pointer != forced_heap_text) return 132;
    if (!heap_form && last_release_pointer != 0) return 133;
    if (lookup_text[0] == '\0') return 134;
    if (!equal_bytes(lookup_text, normalized_text,
                     string_length(normalized_text) + 1))
      return 135;
    if (lookup_result < 0 &&
        !equal_bytes(insert_text, normalized_text,
                     string_length(normalized_text) + 1))
      return 136;
  }
  return 0;
}

// ---------------------------------------------------------------------------
// Entry point.
// ---------------------------------------------------------------------------
extern "C" int test_main() {
  const unsigned saved_head = 0x7f7f1234u;
  fs_backing[0] = saved_head;
  if (test_install_fs(fs_backing) != 0) {
    print("FAIL: FS runtime refused valid test-owned backing\n");
    return 7;
  }
  if (test_install_fs(0) != -22) {
    print("FAIL: FS runtime did not reject null backing with EINVAL\n");
    return 8;
  }
  if (test_get_fs_head() != saved_head) {
    print("FAIL: null FS backing changed FS:[0]\n");
    return 9;
  }
  if (*reinterpret_cast<const unsigned*>(0xbaabc0u) != riff_recovered_test_cookie) {
    print("FAIL: .oracle_cookie is not the original 0xbaabc0 fixture\n");
    return 10;
  }
  if (test_null_and_empty_paths() != 0) {
    print("FAIL: null/empty differential or FS restoration\n");
    return 1;
  }
  if (test_lookup_hits() != 0) {
    print("FAIL: lookup hit, signed map slot, or reference-count update\n");
    return 2;
  }
  if (test_insert_heap_cleanup() != 0) {
    print("FAIL: insertion path, heap temporary cleanup, or call order\n");
    return 3;
  }
  if (test_negative_results_and_signed_slots() != 0) {
    print("FAIL: negative lookup/insertion results or signed addressing\n");
    return 4;
  }
  if (test_cstr_and_cleanup_boundary() != 0) {
    print("FAIL: c_str storage selection or capacity-16 cleanup boundary\n");
    return 5;
  }
  if (test_randomized_specification() != 0) {
    print("FAIL: randomized specification comparison\n");
    return 6;
  }
  print("PASS: original null/empty differential, FS restoration, nonempty "
        "dependency contract, signed map/record arithmetic, cleanup boundary, "
        "1000 deterministic randomized cases\n");
  return 0;
}

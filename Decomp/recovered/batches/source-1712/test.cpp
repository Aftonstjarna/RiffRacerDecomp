// GCC/i386 behavioral harness for the recovered worker-resource state update.
// The original reference is assembled from the accepted registry and linked at
// its original virtual address by the trusted stage.  This test only executes
// original paths that do not call the out-of-scope absolute helpers at
// 0x5c1790 / 0x5c1d70.  Those two paths are checked against the recovered
// source and explicit test-owned dependency stubs.

#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

using namespace riff_recovered;

extern "C" {
void test_write(const char* text, unsigned length);
int test_install_fs(void* storage);
unsigned test_get_fs_head();
void RIFF_RECOVERED_THISCALL original_worker_resource_state_update(
    WorkerResourceList* list);
int test_main();
}

// ---------------------------------------------------------------------------
// Freestanding test support.  No 32-bit C/C++ runtime is linked.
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

static unsigned text_length(const char* text) {
  unsigned n = 0;
  while (text[n] != 0) ++n;
  return n;
}

static void print(const char* text) {
  test_write(text, text_length(text));
}

static void print_u32(uint32_t value) {
  char digits[9];
  for (unsigned i = 0; i != 8; ++i)
    digits[i] = "0123456789abcdef"[(value >> (28 - 4 * i)) & 15u];
  test_write(digits, 8);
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

// ---------------------------------------------------------------------------
// Test fixtures.  WorkerResource is the observed 0xf4-byte object; every
// test object adds a guard tail and the containing fixture adds a salt block so
// out-of-field writes are visible in the full-image comparison.
// ---------------------------------------------------------------------------
static const unsigned kItemCount = 8;
static const unsigned kPointerCount = 12;

struct TestResource {
  WorkerResource resource;
  uint32_t tail[8];
};
static_assert(offsetof(TestResource, tail) == 0xf4, "guard tail offset");

struct Fixture {
  WorkerResourceList list;
  WorkerResource* pointers[kPointerCount];
  TestResource items[kItemCount];
  uint32_t salt[8];
};

static Fixture fixture;

// Separate fixture objects used as aligned byte images for full comparison.
static Fixture initial_image_fixture;
static Fixture original_image_fixture;
static Fixture recovered_image_fixture;
static Fixture expected_image_fixture;
static unsigned char* const initial_image =
    reinterpret_cast<unsigned char*>(&initial_image_fixture);
static unsigned char* const original_image =
    reinterpret_cast<unsigned char*>(&original_image_fixture);
static unsigned char* const recovered_image =
    reinterpret_cast<unsigned char*>(&recovered_image_fixture);
static unsigned char* const expected_image =
    reinterpret_cast<unsigned char*>(&expected_image_fixture);

// ---------------------------------------------------------------------------
// Callback planning and logging.
// ---------------------------------------------------------------------------
struct Plan {
  int slot08;
  int slot20;
  int slot38;
  int action;          // 0 none, 1 shrink end, 2 grow end, 3 shift begin
  int action_value;    // count for 1/2, shift for 3
  int action_extra;    // new count for action 3
  int action_trigger;  // 8, 20, 38, or 0
};

static Plan plans[kItemCount];

struct Event {
  int kind;
  int index;
  int argument;
  int result;
};

static Event events[256];
static Event original_events[256];
static unsigned event_count;
static int callback_error;
static int dependency_calls;
static Fixture* active_fixture;

static int g_count;
static int32_t g_state[kItemCount];
static int g_slot08[kItemCount];
static int g_slot20[kItemCount];
static int g_slot38[kItemCount];
static uint32_t g_c0[kItemCount];
static uint32_t g_c4[kItemCount];
static uint8_t g_d0[kItemCount];
static int32_t g_d4[kItemCount];
static int g_action[kItemCount];
static int g_action_value[kItemCount];
static int g_action_extra[kItemCount];
static int g_action_trigger[kItemCount];

static void record_event(int kind, int index, int argument, int result) {
  if (event_count >= sizeof(events) / sizeof(events[0])) {
    callback_error = 1;
    return;
  }
  events[event_count].kind = kind;
  events[event_count].index = index;
  events[event_count].argument = argument;
  events[event_count].result = result;
  ++event_count;
}

static int resource_index(const WorkerResource* resource) {
  const uintptr_t address = reinterpret_cast<uintptr_t>(resource);
  const uintptr_t base = reinterpret_cast<uintptr_t>(&active_fixture->items[0].resource);
  const uintptr_t limit = base + sizeof(TestResource) * kItemCount;
  if (address < base || address >= limit) return -1;
  const uintptr_t difference = address - base;
  if ((difference % sizeof(TestResource)) != 0) return -1;
  return static_cast<int>(difference / sizeof(TestResource));
}

static int interface_index(const ResourceInterface* interface_object) {
  const uintptr_t address = reinterpret_cast<uintptr_t>(interface_object);
  const uintptr_t resource = address - offsetof(WorkerResource, interface);
  return resource_index(reinterpret_cast<const WorkerResource*>(resource));
}

static void apply_action(int kind, int index) {
  const Plan& plan = plans[index];
  if (plan.action == 0 || plan.action_trigger != kind) return;

  WorkerResourceList& list = active_fixture->list;
  if (plan.action == 1) {
    list.end = list.begin + plan.action_value;
  } else if (plan.action == 2) {
    list.end = list.begin + plan.action_value;
  } else if (plan.action == 3) {
    list.begin = active_fixture->pointers + plan.action_value;
    list.end = list.begin + plan.action_extra;
  }
}

static int RIFF_RECOVERED_THISCALL slot08_callback(ResourceInterface* self) {
  const int index = interface_index(self);
  if (index < 0) {
    callback_error = 1;
    return 0;
  }
  const int result = plans[index].slot08;
  record_event(8, index, 0, result);
  apply_action(8, index);
  return result;
}

static int RIFF_RECOVERED_THISCALL slot20_callback(ResourceInterface* self,
                                                    int argument) {
  const int index = interface_index(self);
  if (index < 0) {
    callback_error = 1;
    return 0;
  }
  if (argument != 0) callback_error = 1;
  const int result = plans[index].slot20;
  record_event(20, index, argument, result);
  apply_action(20, index);
  return result;
}

static int RIFF_RECOVERED_THISCALL slot38_callback(ResourceInterface* self) {
  const int index = interface_index(self);
  if (index < 0) {
    callback_error = 1;
    return 0;
  }
  const int result = plans[index].slot38;
  record_event(38, index, 0, result);
  apply_action(38, index);
  return result;
}

static const ResourceInterfaceVtable test_vtable = {
    0x11111111u, 0x22222222u, slot08_callback, 0x33333333u, 0x44444444u,
    0x55555555u, 0x66666666u, 0x77777777u, slot20_callback, 0x88888888u,
    0x99999999u, 0xaaaaaaaau, 0xbbbbbbbbu, 0xccccccccu, slot38_callback};

// ---------------------------------------------------------------------------
// Out-of-scope original helpers.  These are test-owned stubs for the two
// dependency VAs.  They also mutate caller-visible fields so the test can
// verify the reconstructed caller's post-call write order.
// ---------------------------------------------------------------------------
void RIFF_RECOVERED_THISCALL WorkerResource::begin_transfer() {
  const int index = resource_index(this);
  ++dependency_calls;
  record_event(0x1790, index, 0, 0);
  state = 0x55;
  result_source = 0xdeadbeefu;
}

void RIFF_RECOVERED_THISCALL WorkerResource::continue_transfer() {
  const int index = resource_index(this);
  ++dependency_calls;
  record_event(0x1d70, index, 0, 0);
  state = 0x77;
}

// ---------------------------------------------------------------------------
// Setup.
// ---------------------------------------------------------------------------
static void fill_pattern(unsigned char* bytes, unsigned count, unsigned seed) {
  for (unsigned i = 0; i != count; ++i)
    bytes[i] = static_cast<unsigned char>(seed + i * 73u + (i >> 1));
}

static void reset_case_globals() {
  for (unsigned i = 0; i != kItemCount; ++i) {
    g_state[i] = 0;
    g_slot08[i] = 1;
    g_slot20[i] = 0;
    g_slot38[i] = static_cast<int>(0x100u + i);
    g_c0[i] = 0xc0000000u + i;
    g_c4[i] = 0xc4000000u + i;
    g_d0[i] = 0;
    g_d4[i] = static_cast<int32_t>(0xd4000000u + i);
    g_action[i] = 0;
    g_action_value[i] = 0;
    g_action_extra[i] = 0;
    g_action_trigger[i] = 0;
  }
  g_count = 0;
}

static void build_fixture() {
  unsigned char* bytes = reinterpret_cast<unsigned char*>(&fixture);
  fill_pattern(bytes, sizeof(Fixture), 0x20u);

  fixture.list.vtable = 0x0badf00du;
  fixture.list.begin = fixture.pointers;
  fixture.list.end = fixture.pointers + g_count;
  fixture.list.capacity = fixture.pointers + kPointerCount;

  for (unsigned i = 0; i != kPointerCount; ++i)
    fixture.pointers[i] = &fixture.items[i % kItemCount].resource;

  for (unsigned i = 0; i != kItemCount; ++i) {
    TestResource& item = fixture.items[i];
    item.resource.main_vtable = 0x22220000u + i;
    item.resource.unknown_04 = 0x33330000u + i;
    item.resource.interface.vtable = &test_vtable;
    fill_pattern(item.resource.unknown_0c_to_63, 0x58, 0x4000u + i);
    item.resource.state = g_state[i];
    fill_pattern(item.resource.unknown_68_to_bf, 0x58, 0x5000u + i);
    item.resource.result_source = g_c0[i];
    item.resource.saved_result = g_c4[i];
    fill_pattern(item.resource.unknown_c8_to_cf, 8, 0x6000u + i);
    item.resource.completed = g_d0[i];
    fill_pattern(item.resource.unknown_d1_to_d3, 3, 0x7000u + i);
    item.resource.result = g_d4[i];
    for (unsigned j = 0; j != 8; ++j)
      item.tail[j] = 0xabc00000u + i * 16u + j;

    plans[i].slot08 = g_slot08[i];
    plans[i].slot20 = g_slot20[i];
    plans[i].slot38 = g_slot38[i];
    plans[i].action = g_action[i];
    plans[i].action_value = g_action_value[i];
    plans[i].action_extra = g_action_extra[i];
    plans[i].action_trigger = g_action_trigger[i];
  }

  for (unsigned i = 0; i != 8; ++i)
    fixture.salt[i] = 0x5a17e000u + i;
}

static void make_initial_image() {
  build_fixture();
  copy_bytes(initial_image, &fixture, sizeof(Fixture));
}

static void restore_initial() {
  copy_bytes(&fixture, initial_image, sizeof(Fixture));
  active_fixture = &fixture;
  event_count = 0;
  callback_error = 0;
  dependency_calls = 0;
}

static bool safe_for_original() {
  // The original makes absolute calls for these two combinations.  Those
  // helper bodies are outside the accepted reference registry and cannot be
  // executed by this harness.
  for (unsigned i = 0; i != kItemCount; ++i) {
    if (g_state[i] == 1 && g_slot08[i] == 3) return false;
    if (g_state[i] == 2 && g_slot20[i] == 1) return false;
  }
  return true;
}

static int direct_failure(const char* label, uint32_t code) {
  print("FAIL direct case ");
  print(label);
  print(" code ");
  print_u32(code);
  print("\n");
  return 1;
}

static bool compare_direct(const char* label) {
  if (!safe_for_original()) {
    print("internal error: unsafe direct configuration\n");
    return false;
  }
  make_initial_image();

  restore_initial();
  if (test_get_fs_head() != 0x5a5a1234u) return false;
  original_worker_resource_state_update(&fixture.list);
  if (test_get_fs_head() != 0x5a5a1234u) {
    (void)direct_failure(label, 1);
    return false;
  }
  const unsigned original_event_count = event_count;
  const int original_dependency_calls = dependency_calls;
  const int original_callback_error = callback_error;
  copy_bytes(original_events, events, sizeof(Event) * original_event_count);
  copy_bytes(original_image, &fixture, sizeof(Fixture));

  restore_initial();
  fixture.list.update();
  if (test_get_fs_head() != 0x5a5a1234u) {
    (void)direct_failure(label, 2);
    return false;
  }
  copy_bytes(recovered_image, &fixture, sizeof(Fixture));

  if (original_callback_error || callback_error) {
    (void)direct_failure(label, 3);
    return false;
  }
  if (original_dependency_calls != 0 || dependency_calls != 0) {
    (void)direct_failure(label, 4);
    return false;
  }
  if (event_count != original_event_count) {
    (void)direct_failure(label, 5);
    return false;
  }
  if (!equal_bytes(events, original_events, sizeof(Event) * event_count)) {
    (void)direct_failure(label, 6);
    return false;
  }
  if (!equal_bytes(recovered_image, original_image, sizeof(Fixture))) {
    (void)direct_failure(label, 7);
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Hand-written direct cases.
// ---------------------------------------------------------------------------
static bool direct_empty_nonnull() {
  reset_case_globals();
  g_count = 0;
  return compare_direct("empty-nonnull");
}

static bool direct_empty_null() {
  reset_case_globals();
  g_count = 0;
  make_initial_image();
  reinterpret_cast<Fixture*>(initial_image)->list.begin = 0;
  reinterpret_cast<Fixture*>(initial_image)->list.end = 0;
  // compare_direct rebuilds the image, so run this one manually.
  copy_bytes(&fixture, initial_image, sizeof(Fixture));
  active_fixture = &fixture;
  event_count = 0; callback_error = 0; dependency_calls = 0;
  original_worker_resource_state_update(&fixture.list);
  if (test_get_fs_head() != 0x5a5a1234u) return false;
  copy_bytes(original_image, &fixture, sizeof(Fixture));
  const unsigned original_event_count = event_count;
  copy_bytes(&fixture, initial_image, sizeof(Fixture));
  active_fixture = &fixture;
  event_count = 0; callback_error = 0; dependency_calls = 0;
  fixture.list.update();
  if (test_get_fs_head() != 0x5a5a1234u) return false;
  if (event_count != original_event_count || callback_error) return false;
  return equal_bytes(&fixture, original_image, sizeof(Fixture));
}

static bool direct_unknown_states() {
  reset_case_globals();
  g_count = 4;
  g_state[0] = 0;
  g_state[1] = 3;
  g_state[2] = -1;
  g_state[3] = static_cast<int32_t>(0x80000000u);
  return compare_direct("unknown-states");
}

static bool direct_state1_noop() {
  reset_case_globals();
  g_count = 1;
  g_state[0] = 1;
  g_slot08[0] = 1;
  return compare_direct("state1-noop");
}

static bool direct_state1_commit(int slot08_value, int slot38_value,
                                 uint32_t source, uint32_t saved,
                                 uint8_t completed, int32_t old_result,
                                 const char* label) {
  reset_case_globals();
  g_count = 1;
  g_state[0] = 1;
  g_slot08[0] = slot08_value;
  g_slot38[0] = slot38_value;
  g_c0[0] = source;
  g_c4[0] = saved;
  g_d0[0] = completed;
  g_d4[0] = old_result;
  return compare_direct(label);
}

static bool direct_state2_noop(int slot20_value, const char* label) {
  reset_case_globals();
  g_count = 1;
  g_state[0] = 2;
  g_slot20[0] = slot20_value;
  return compare_direct(label);
}

static bool direct_state2_commit(int slot20_value, int slot38_value,
                                 uint32_t source, uint32_t saved,
                                 uint8_t completed, int32_t old_result,
                                 const char* label) {
  reset_case_globals();
  g_count = 1;
  g_state[0] = 2;
  g_slot20[0] = slot20_value;
  g_slot38[0] = slot38_value;
  g_c0[0] = source;
  g_c4[0] = saved;
  g_d0[0] = completed;
  g_d4[0] = old_result;
  return compare_direct(label);
}

static bool direct_mixed() {
  reset_case_globals();
  g_count = 6;
  const int32_t states[6] = {1, 2, 0, 1, 2, 3};
  const int slot08s[6] = {1, 1, 1, 4, 1, 1};
  const int slot20s[6] = {0, 2, 0, 0, 0, 0};
  const int slot38s[6] = {0x101, 0x202, 0x303, 0x404, 0x505, 0x606};
  for (unsigned i = 0; i != 6; ++i) {
    g_state[i] = states[i];
    g_slot08[i] = slot08s[i];
    g_slot20[i] = slot20s[i];
    g_slot38[i] = slot38s[i];
    g_c0[i] = 0x70000000u + i;
    g_c4[i] = 0x71000000u + i;
    g_d0[i] = static_cast<uint8_t>(i & 1u);
    g_d4[i] = static_cast<int32_t>(0x72000000u + i);
  }
  return compare_direct("mixed");
}

static bool direct_shrink_first() {
  reset_case_globals();
  g_count = 3;
  g_state[0] = 1;
  g_slot08[0] = 1;
  g_action[0] = 1;
  g_action_value[0] = 1;
  g_action_trigger[0] = 8;
  return compare_direct("shrink-first");
}

static bool direct_grow_first() {
  reset_case_globals();
  g_count = 1;
  g_state[0] = 1;
  g_slot08[0] = 1;
  g_action[0] = 2;
  g_action_value[0] = 3;
  g_action_trigger[0] = 8;
  g_state[1] = 2;
  g_slot20[1] = 0;
  g_state[2] = 0;
  return compare_direct("grow-first");
}

static bool direct_shrink_to_zero() {
  reset_case_globals();
  g_count = 2;
  g_state[0] = 2;
  g_slot20[0] = 0;
  g_action[0] = 1;
  g_action_value[0] = 0;
  g_action_trigger[0] = 20;
  return compare_direct("shrink-zero");
}

static bool direct_commit_then_grow() {
  reset_case_globals();
  g_count = 2;
  g_state[0] = 1;
  g_slot08[0] = 0;
  g_slot38[0] = 0x12345678;
  g_c0[0] = 0xabcdef01u;
  g_c4[0] = 0x11111111u;
  g_action[0] = 2;
  g_action_value[0] = 4;
  g_action_trigger[0] = 38;
  g_state[1] = 2;
  g_slot20[1] = 2;
  g_slot38[1] = 0x22222222;
  g_state[2] = 1;
  g_slot08[2] = 1;
  g_state[3] = 0;
  return compare_direct("commit-grow");
}

static bool direct_shift_begin() {
  reset_case_globals();
  g_count = 3;
  g_state[0] = 1;
  g_slot08[0] = 1;
  g_action[0] = 3;
  g_action_value[0] = 1;
  g_action_extra[0] = 3;
  g_action_trigger[0] = 8;
  g_state[2] = 2;
  g_slot20[2] = 0;
  g_state[3] = 0;
  return compare_direct("shift-begin");
}

// ---------------------------------------------------------------------------
// Recovered-only dependency paths.  The original's direct absolute calls at
// 0x5c1790 / 0x5c1d70 are outside the accepted reference registry, so these
// paths cannot be executed in the original.  The stub records the call and
// mutates caller-visible fields; expected_image applies those documented
// side effects plus the caller's observed post-call store.
// ---------------------------------------------------------------------------
static bool check_dependency_state1() {
  reset_case_globals();
  g_count = 1;
  g_state[0] = 1;
  g_slot08[0] = 3;
  g_slot38[0] = 0x13579bdf;
  g_c0[0] = 0x2468ace0u;
  g_c4[0] = 0x11223344u;
  g_d0[0] = 0;
  g_d4[0] = static_cast<int32_t>(0x55667788u);
  make_initial_image();
  copy_bytes(expected_image, initial_image, sizeof(Fixture));

  Fixture* expected = reinterpret_cast<Fixture*>(expected_image);
  expected->items[0].resource.result_source = 0xdeadbeefu;
  expected->items[0].resource.state = 2;

  restore_initial();
  fixture.list.update();
  if (test_get_fs_head() != 0x5a5a1234u) return false;
  if (callback_error || dependency_calls != 1) return false;
  if (event_count != 2) return false;
  if (events[0].kind != 8 || events[0].index != 0) return false;
  if (events[1].kind != 0x1790 || events[1].index != 0) return false;
  return equal_bytes(&fixture, expected_image, sizeof(Fixture));
}

static bool check_dependency_state2() {
  reset_case_globals();
  g_count = 1;
  g_state[0] = 2;
  g_slot20[0] = 1;
  g_slot38[0] = 0x24681357;
  g_c0[0] = 0x0badc0deu;
  g_c4[0] = 0x76543210u;
  g_d0[0] = 1;
  g_d4[0] = static_cast<int32_t>(0x99aabbccu);
  make_initial_image();
  copy_bytes(expected_image, initial_image, sizeof(Fixture));

  Fixture* expected = reinterpret_cast<Fixture*>(expected_image);
  expected->items[0].resource.state = 0x77;

  restore_initial();
  fixture.list.update();
  if (test_get_fs_head() != 0x5a5a1234u) return false;
  if (callback_error || dependency_calls != 1) return false;
  if (event_count != 2) return false;
  if (events[0].kind != 20 || events[0].index != 0 || events[0].argument != 0)
    return false;
  if (events[1].kind != 0x1d70 || events[1].index != 0) return false;
  return equal_bytes(&fixture, expected_image, sizeof(Fixture));
}

static bool check_dependency_mixed() {
  reset_case_globals();
  g_count = 3;
  g_state[0] = 1;
  g_slot08[0] = 3;
  g_state[1] = 2;
  g_slot20[1] = 1;
  g_state[2] = 1;
  g_slot08[2] = 3;
  make_initial_image();
  copy_bytes(expected_image, initial_image, sizeof(Fixture));

  Fixture* expected = reinterpret_cast<Fixture*>(expected_image);
  // Items 0 and 2 take begin_transfer; item 1 takes continue_transfer.
  for (unsigned i = 0; i < 3; i += 2) {
    expected->items[i].resource.result_source = 0xdeadbeefu;
    expected->items[i].resource.state = 2;
  }
  expected->items[1].resource.state = 0x77;

  restore_initial();
  fixture.list.update();
  if (test_get_fs_head() != 0x5a5a1234u) return false;
  if (callback_error || dependency_calls != 3) return false;
  if (event_count != 6) return false;
  const int kinds[6] = {8, 0x1790, 20, 0x1d70, 8, 0x1790};
  const int indices[6] = {0, 0, 1, 1, 2, 2};
  for (unsigned i = 0; i != 6; ++i) {
    if (events[i].kind != kinds[i] || events[i].index != indices[i]) return false;
  }
  return equal_bytes(&fixture, expected_image, sizeof(Fixture));
}

// ---------------------------------------------------------------------------
// Deterministic randomized direct comparison.
// ---------------------------------------------------------------------------
static uint32_t random_state = 0x5a17e341u;
static uint32_t random_word() {
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state;
}

static int random_choice(const int* values, unsigned count) {
  return values[random_word() % count];
}

static bool random_direct_case(unsigned serial) {
  reset_case_globals();
  g_count = static_cast<int>(random_word() % 7u);

  const int32_t states[] = {0, 1, 2, 3, 4, -1,
                            static_cast<int32_t>(0x7fffffffu),
                            static_cast<int32_t>(0x80000000u), 0x100, -2};
  const int safe08[] = {1, 0, 2, 4, -1,
                        static_cast<int>(0x7fffffffu),
                        static_cast<int>(0x80000000u)};
  const int safe20[] = {0, 2, 3, -1,
                        static_cast<int>(0x7fffffffu),
                        static_cast<int>(0x80000000u)};

  for (unsigned i = 0; i != kItemCount; ++i) {
    g_state[i] = random_choice(states, sizeof(states) / sizeof(states[0]));
    g_slot08[i] = random_choice(safe08, sizeof(safe08) / sizeof(safe08[0]));
    g_slot20[i] = random_choice(safe20, sizeof(safe20) / sizeof(safe20[0]));
    g_slot38[i] = static_cast<int>(random_word());
    g_c0[i] = random_word();
    g_c4[i] = random_word();
    g_d0[i] = static_cast<uint8_t>(random_word() & 1u);
    g_d4[i] = static_cast<int32_t>(random_word());
  }

  if (g_count > 0 && (random_word() & 1u) != 0) {
    int trigger = 0;
    if (g_state[0] == 1) trigger = 8;
    else if (g_state[0] == 2) trigger = 20;
    if (trigger != 0) {
      const unsigned action = random_word() % 3u;
      g_action[0] = static_cast<int>(action + 1u);
      g_action_trigger[0] = trigger;
      if (action == 0) {
        g_action_value[0] = static_cast<int>(random_word() % (unsigned)(g_count + 1));
      } else if (action == 1) {
        const unsigned room = 8u - static_cast<unsigned>(g_count);
        g_action_value[0] = g_count + static_cast<int>(random_word() % (room + 1u));
      } else {
        const unsigned room = 8u - static_cast<unsigned>(g_count);
        const unsigned shift = 1u + (room == 0 ? 0u : random_word() % room);
        const unsigned new_count = random_word() % (8u - shift + 1u);
        g_action_value[0] = static_cast<int>(shift);
        g_action_extra[0] = static_cast<int>(new_count);
      }
    }
  }

  if (!compare_direct("random")) {
    print("random serial ");
    print_u32(serial);
    print("\n");
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
// Entry point.
// ---------------------------------------------------------------------------
static uint32_t fs_storage[8] = {0x5a5a1234u, 0x11111111u, 0x22222222u,
                                 0x33333333u, 0x44444444u, 0x55555555u,
                                 0x66666666u, 0x77777777u};

extern "C" int test_main() {
  if (test_install_fs(fs_storage) != 0) return 100;
  if (test_get_fs_head() != 0x5a5a1234u) return 101;

  if (!direct_empty_nonnull()) return 1;
  if (!direct_empty_null()) return 2;
  if (!direct_unknown_states()) return 3;
  if (!direct_state1_noop()) return 4;
  if (!direct_state1_commit(0, 0, 0xaaaaaaaa, 0xbbbbbbbb, 0, 0xcccccccc,
                            "state1-commit-0")) return 5;
  if (!direct_state1_commit(2, 0x7fffffff, 0x12345678, 0x87654321, 1,
                            static_cast<int32_t>(0x80000000u),
                            "state1-commit-2")) return 6;
  if (!direct_state1_commit(4, -1, 0xffffffff, 0, 0, 1,
                            "state1-commit-4")) return 7;
  if (!direct_state1_commit(-1, 0x01020304, 0xdeadbeef, 0xfeedface, 1, -1,
                            "state1-commit-neg")) return 8;
  if (!direct_state2_noop(0, "state2-noop-0")) return 9;
  if (!direct_state2_noop(3, "state2-noop-3")) return 10;
  if (!direct_state2_noop(-1, "state2-noop-neg")) return 11;
  if (!direct_state2_noop(static_cast<int>(0x80000000u), "state2-noop-min"))
    return 12;
  if (!direct_state2_commit(2, 0x12345678, 0x11112222, 0x33334444, 0,
                            0x55556666, "state2-commit-a")) return 13;
  if (!direct_state2_commit(2, -1, 0xaaaabbbb, 0xccccdddd, 1, 0,
                            "state2-commit-b")) return 14;
  if (!direct_mixed()) return 15;
  if (!direct_shrink_first()) return 16;
  if (!direct_grow_first()) return 17;
  if (!direct_shrink_to_zero()) return 18;
  if (!direct_commit_then_grow()) return 19;
  if (!direct_shift_begin()) return 20;

  for (unsigned i = 0; i != 4096; ++i)
    if (!random_direct_case(i)) return 200;

  if (!check_dependency_state1()) return 30;
  if (!check_dependency_state2()) return 31;
  if (!check_dependency_mixed()) return 32;

  if (test_get_fs_head() != 0x5a5a1234u) return 102;
  for (unsigned i = 1; i != 8; ++i) {
    const uint32_t expected = 0x11111111u * i;
    if (fs_storage[i] != expected) return 103;
  }

  print("PASS: 20 direct edge cases, 4096 randomized direct cases, "
        "3 recovered dependency-path checks\n");
  return 0;
}

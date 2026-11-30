#include "impl.hpp"
#ifdef _MSC_VER
#include <new>
#endif

#if defined(_MSC_VER)
#define VIEW_THISCALL __thiscall
#elif defined(__i386__)
#define VIEW_THISCALL __attribute__((thiscall))
#else
#define VIEW_THISCALL
#endif

// The table is a vbtable-like object: its second 32-bit entry is the byte
// displacement from the view pointer to the ref-counted subobject.
struct ViewOffsetTable { int32_t unknown; int32_t reference_offset; };
struct WorkerView { ViewOffsetTable* offsets; };
typedef void (VIEW_THISCALL *DeletingFunction)(void*, unsigned);
struct ReferenceVtable { DeletingFunction destroy; };
struct ReferenceSubobject { ReferenceVtable* vtable; uint32_t count; };

static ReferenceSubobject* reference_of(WorkerView* view) {
    return reinterpret_cast<ReferenceSubobject*>(
        reinterpret_cast<char*>(view) + view->offsets->reference_offset);
}

// VA 0x43ee60; caller 0x43ef50 grows capacity before tail-calling this.
// The input capacity must cover the current range. Allocation errors do not
// return; C++ exceptions from the copy operation release the new allocation.
void WorkerViewPointerVector::reallocate(uint32_t capacity) {
    WorkerView** replacement = 0;
    if (capacity != 0) {
        if (capacity > 0x3fffffffu)
            worker_view_bad_alloc();
        replacement = static_cast<WorkerView**>(worker_view_allocate(capacity * 4u));
        if (!replacement)
            worker_view_bad_alloc();
    }
#ifdef _MSC_VER
    try {
#endif
        WorkerView** dest = replacement;
        for (WorkerView** source = begin; source != end; ++source, ++dest) {
            if (dest) {
                WorkerView* view = *source;
                *dest = view;
                if (view)
                    ++reference_of(view)->count;
            }
        }
#ifdef _MSC_VER
    } catch (...) {
        worker_view_deallocate(replacement);
        throw;
    }
#endif
    const ptrdiff_t count = begin ? end - begin : 0;
    if (begin) {
        for (WorkerView** source = begin; source != end; ++source) {
            WorkerView* view = *source;
            if (view) {
                ReferenceSubobject* ref = reference_of(view);
                if (--ref->count == 0)
                    ref->vtable->destroy(ref, 1);
            }
        }
        worker_view_deallocate(begin);
    }
    begin = replacement;
    capacity_end = replacement ? replacement + capacity : replacement;
    end = replacement ? replacement + count : replacement;
}

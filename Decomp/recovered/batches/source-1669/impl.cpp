#include "impl.hpp"

namespace riff {

// The port must bind this to the UI definition singleton.  The original code
// reads the pointer from absolute address 0xBFBAA4 on every call.
DefinitionTable* definition_table = 0;

void UiSprite::set_definition(uint32_t index) {
    DefinitionTable* table = definition_table;

    // Unsigned comparison: an index at or beyond count (including all values
    // with the high bit set) selects element zero rather than failing.
    Definition* definition;
    if (index < table->count) {
        definition = reinterpret_cast<Definition*>(
            reinterpret_cast<uintptr_t>(table->definitions) + index * 0x64u);
    } else {
        definition = table->definitions;
    }

    SpriteRecord* record = first_record;
    ReferenceView* visual = record->visual;
    record->definition = definition; // stored before any dependency call

    if (visual) {
        // The original increments the intrusive reference count here.  The
        // out-of-scope apply helper receives the pointer by value and releases
        // that reference on return, so the net count is unchanged on the
        // normal path.  See impl.hpp for the dependency contract.
        visual->retain();
        definition->apply_to(visual);

        // The original reloads the record slot after the helper and reads the
        // option byte afterwards; both are observable if the helper mutates
        // through an alias.  The flag call is unconditional in that path.
        ReferenceView* current = record->visual;
        current->set_resource_flag(static_cast<unsigned>(flags_174 & 1u));
    }
}

} // namespace riff

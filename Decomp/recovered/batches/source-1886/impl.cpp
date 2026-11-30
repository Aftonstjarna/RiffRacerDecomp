#include "impl.hpp"

// Game.exe 0x423290, with allocation and narrow move dependencies represented
// by their observed normal-path behavior (0x423560 and 0x416af0).
TreeNode* Tree::construct_narrow_move(uint32_t, NarrowString** source, uint32_t) {
    TreeNode* node = static_cast<TreeNode*>(tree_node_allocate(44));
    if (!node)
        tree_node_allocation_failure(); // Original helper expects this not to return.
    node->left = head;
    node->parent = head;
    node->right = head;
    node->color = 0;
    node->is_nil = 0;

    NarrowString* from = *source;
    NarrowString* to = &node->key;
    to->capacity = 15;
    to->length = 0;
    to->storage.small[0] = 0;
    if (from->capacity < 16) {
        uint32_t count = from->length + 1;
        if (count != 0)
            tree_narrow_memmove(to->storage.small, from->storage.small, count);
    } else {
        to->storage.heap = from->storage.heap;
        from->storage.heap = 0;
    }
    to->length = from->length;
    to->capacity = from->capacity;
    from->capacity = 15;
    from->length = 0;
    from->storage.small[0] = 0;
    node->mapped = 0;
    return node;
}

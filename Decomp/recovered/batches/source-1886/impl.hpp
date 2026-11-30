#ifndef RIFF_TREE_NODE_CONSTRUCT_HPP
#define RIFF_TREE_NODE_CONSTRUCT_HPP
#include <stdint.h>

// Layouts describe the 32-bit original; the tree's first member is its head.
struct NarrowString {
    union Storage { char small[16]; char* heap; } storage;
    uint32_t length;
    uint32_t capacity;
};
struct TreeNode {
    TreeNode* left;
    TreeNode* parent;
    TreeNode* right;
    uint8_t color;
    uint8_t is_nil;
    uint8_t padding[2];
    NarrowString key;
    uint32_t mapped;
};
struct Tree {
    TreeNode* head;
    // The unused arguments correspond to the first and third stack slots.
    TreeNode* construct_narrow_move(uint32_t unused1, NarrowString** source,
                                    uint32_t unused3);
};
// Allocation and byte movement are external dependencies, not recovered here.
extern "C" void* tree_node_allocate(uint32_t bytes);
extern "C" void tree_node_allocation_failure();
extern "C" void* tree_narrow_memmove(void* dst, const void* src, uint32_t count);
#endif

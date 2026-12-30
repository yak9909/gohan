#pragma once
#include <stddef.h>
// PC試験用のアドレス表の代役。実機の木の並べ替え自体を試しているわけではない。
#define rbtree_item(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
typedef struct rbtree_node { struct rbtree_node *next; } rbtree_node_t;
typedef struct rbtree { rbtree_node_t *head; int (*compare)(const rbtree_node_t *, const rbtree_node_t *); } rbtree_t;
static inline void rbtree_init(rbtree_t *tree, int (*compare)(const rbtree_node_t *, const rbtree_node_t *)) {
    tree->head = 0; tree->compare = compare;
}
static inline rbtree_node_t *rbtree_find(const rbtree_t *tree, const rbtree_node_t *node) {
    for (rbtree_node_t *p = tree->head; p; p = p->next) if (!tree->compare(p, node)) return p;
    return 0;
}
static inline rbtree_node_t *rbtree_insert(rbtree_t *tree, rbtree_node_t *node) {
    if (rbtree_node_t *found = rbtree_find(tree, node)) return found;
    node->next = tree->head; tree->head = node; return node;
}
static inline rbtree_node_t *rbtree_remove(rbtree_t *tree, rbtree_node_t *node, void (*destroy)(rbtree_node_t *)) {
    for (rbtree_node_t **p = &tree->head; *p; p = &(*p)->next) if (*p == node) {
        *p = node->next; destroy(node); return 0;
    }
    return 0;
}

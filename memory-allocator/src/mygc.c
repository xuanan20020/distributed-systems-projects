#include "mymalloc.h"
#include <sys/mman.h>
#include <assert.h>
#include <stdbool.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

typedef struct Block{
    size_t size;          // Size of the block, including the header and footer
    struct Block *next;   // Pointer to the next block in the free list
    struct Block *prev;   // Pointer to the previous block in the free list
    // Footer is stored at the end of the block, and contains size as well
} Block;

#define MAX_CHUNKS 2000 // Max number of chunks
typedef struct {
    Block *start_post;
    Block *end_post;
} MemChunk; //Store all the fence posts for each chunk

MemChunk chunk_list[MAX_CHUNKS];
size_t chunk_count = 0; //Increment everytime request_memory is used
                        //Since we can assume munmap will never be called(not in specs)

// Size of meta-data per Block
const size_t kBlockMetadataSize = sizeof(Block);
const size_t footerSize = sizeof(size_t);
const size_t kMaxAllocationSize = ((8ull << 22) - kBlockMetadataSize);
// Macro to get pointer to the footer of a block
#define FOOTER(block) (size_t *)((size_t)(block) + block->size - footerSize) //go to 'next' block, then go back by footerSize.
// Macros for allocated_bit manipulation
#define SET_ALLOCATED(block) (block->size |= 1, *FOOTER(block) |= 1)
#define SET_FREE(block) (block->size &= ~1, *FOOTER(block) &= ~1)
#define IS_ALLOCATED(block) (block->size & 1)
#define BLOCK_SIZE(block) (block->size & ~7)
// Additional macros for fencepost bit manipulation
#define SET_FENCEPOST(block) (block->size |= 2, *FOOTER(block) |= 2)
#define CLEAR_FENCEPOST(block) (block->size &= ~2, *FOOTER(block) &= ~2)
#define IS_FENCEPOST(block) (block->size & 2)
// Additional macros for mark bit manipulation
#define SET_MARK(block) (block->size |=4, *FOOTER(block) |= 4)
#define CLEAR_MARK(block) (block->size &= ~4,*FOOTER(block) &= ~4)
#define IS_MARKED(block) (block->size & 4)

//List of pointers to root of different-size block
// The size of the block will increase constantly 8,16,...
Block* free_lists[N_LISTS] = {NULL};

//Used List
static Block* used_list_head = NULL;

// Helper function to determine the list index for a block
int list_index_for_block(size_t size) {
    //size will always be a multiple of 8
    int index = (size / 8) - 1;
    if (index >= N_LISTS) {
        index = N_LISTS - 1;
    }
    return index;
}
void insert_into_used_list(Block *block) {
    block->prev = NULL;
    block->next = used_list_head;
    if (used_list_head) {
        used_list_head->prev = block;
    }
    used_list_head = block;
}
void remove_from_used_list(Block *block) {
    //if it not head of the list
    if (block->prev) {
        block->prev->next = block->next;
        //if it is
    } else {
        used_list_head = block->next;
    }
    if (block->next) {
        block->next->prev = block->prev;
    }
  
}
void insert_into_free_list(Block *block) {
    int index = list_index_for_block(BLOCK_SIZE(block));
    block->prev = NULL;
    block->next = free_lists[index];
    if (free_lists[index]) {
        free_lists[index]->prev = block;
    }
    free_lists[index] = block;
}

void remove_from_free_list(Block *block) {
    int index = list_index_for_block(BLOCK_SIZE(block));
    //if it not head of the list
    if (block->prev) {
        block->prev->next = block->next;
        //if it is
    } else {
        free_lists[index] = block->next;
    }
    if (block->next) {
        block->next->prev = block->prev;
    }
}

//Root of free list
static Block *free_list_head = NULL;

// Round up for alignment.
inline static size_t round_up(size_t size, size_t alignment) {
  const size_t mask = alignment - 1;
  return (size + mask) & ~mask;
}
inline static void *get_data(Block* block) {
  // We convert the Chunk address to a size_t and get the data address by
  // adding the meta-data size
  return (void *)(((size_t)block) + kBlockMetadataSize);
}
inline static Block *get_block(void *ptr) {
  // We convert the data address to a size_t and get the Chunk address by
  // subtracting the meta-data size
  return (Block *)(((size_t)ptr) - kBlockMetadataSize);
}
 // The only way to get extra mem from OS
Block* request_memory(size_t size) {
    // Assert that size is a multiple of Arena_Size
    assert(size % ARENA_SIZE == 0);

    // Request memory using mmap
    // Start_block = Fence Post 1 ++ Main_block ++ Fence Post 2
    Block* start_block = (Block*)mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, 0, 0);
    if (start_block == MAP_FAILED) {
        perror("Failed to request mem using mmap!");
        exit(EXIT_FAILURE);
    }

    // Initialize the first fencepost
    start_block->size = kBlockMetadataSize;
    SET_FENCEPOST(start_block);
    SET_ALLOCATED(start_block);

    // Calculate the size for the main block
    // Leaving a block's worth of mem unused
    // So the end_fencepost dont coincide with end of chunk(seg fault on *FOOTER)
    size_t main_block_size = round_up(size - 3 * kBlockMetadataSize,kAlignment);

    // Setup the main block (which follows the first fencepost)
    Block* main_block = (Block*)((char*)start_block + sizeof(Block));
    main_block->size = main_block_size;
    *FOOTER(main_block) = main_block_size;
    SET_FREE(main_block);

    // Initialize the second fencepost
    Block* end_fencepost = (Block*)((char*)main_block + main_block_size);
    end_fencepost->size = kBlockMetadataSize;
    SET_FENCEPOST(end_fencepost);
    SET_ALLOCATED(end_fencepost);

    start_block->next = main_block;
    main_block->prev = start_block;
    main_block->next = end_fencepost;
    end_fencepost->prev = main_block;
    // After successfully getting the memory from mmap
    if (chunk_count < MAX_CHUNKS) {
        chunk_list[chunk_count].start_post = start_block;
        chunk_list[chunk_count].end_post = end_fencepost;
        chunk_count++;
    } else {
        perror("Exceeded maximum memory chunks");
        exit(EXIT_FAILURE);
    }
    return main_block;
}

void initialize_arena() {
    for (int i = 0; i < N_LISTS; i++) {
        free_lists[i] = NULL;
    }
}

static Block *split_block(Block *block, size_t size) {
    assert(!IS_ALLOCATED(block));

    size_t block_total_size = BLOCK_SIZE(block);
    size_t remaining = block_total_size - size-(kBlockMetadataSize<<1);

    if (remaining >= kMinAllocationSize) {
        Block *new_block = (Block *)((size_t) block + remaining);

        new_block->size = size;
        new_block->next = NULL;
        new_block->prev = NULL;
        *FOOTER(new_block) = size;
        //remove before shrinking
        remove_from_free_list(block);
        //shorten original block
        block->size = remaining;
        *FOOTER(block) = remaining;
        SET_FREE(block);
        insert_into_free_list(block);
        SET_ALLOCATED(new_block);
        return new_block;
    }else{
    // If block isn't split, return it as is
    // Dereference block's pointers as block is now allocated
    block->next = NULL;
    block->prev = NULL;
    SET_ALLOCATED(block);
    remove_from_free_list(block);
    return block;
    }
}


static void *start_of_stack = NULL;

// Call this function in your test code (at the start of main)
void set_start_of_stack(void *start_addr) {
  start_of_stack = start_addr;
}

void *my_malloc_gc(size_t size) {
  if (size == 0 || size > kMaxAllocationSize) return NULL;
    if (!free_lists[0]) initialize_arena(); // Ensure our arena is initialized

    size_t aligned_size = round_up(size + kBlockMetadataSize + footerSize, kAlignment);
    int index = list_index_for_block(aligned_size);

    for (int i = index + 1; i < N_LISTS; i++) {
        Block *current = free_lists[i];
        while (current) {
            if (!IS_ALLOCATED(current) && BLOCK_SIZE(current) >= aligned_size) {
                // Split the block if it's too large
                // Probably only happens when block is at the last list (of varying sizes).
                current = split_block(current, aligned_size);
                return get_data(current);
            }
            current = current->next;
        }
    }

    // If we're here, it means no suitable block was found.
    // Hence, we request more memory from the OS using mmap.
    size_t required_pages = (aligned_size + ARENA_SIZE - 1) / ARENA_SIZE; // Calculate required pages for the size
    size_t request_size = required_pages * ARENA_SIZE; // Find a multiple of ARENA_SIZE that's enough for the request

    Block *new_block = request_memory(request_size);
    Block *allocated_block = split_block(new_block, aligned_size);
    if (allocated_block) {
        return get_data(allocated_block);
    }
    // If allocation fails for some reason, return NULL.
    return NULL;
}
// Checks if the given pointer is within a plausible range of memory addresses managed by our allocator

inline static bool is_plausible_ptr(void *ptr) {
    for (size_t i = 0; i < chunk_count; i++) {
        if (ptr >= (void *)chunk_list[i].start_post && ptr <= (void *)chunk_list[i].end_post) {
            Block* b = (Block*) ptr;
            return ((size_t)ptr % kAlignment == 0) && (IS_ALLOCATED(b));
        }
    }
    return false;
}

// Given a block, this function returns the block physically to its left or NULL if no such block exists.
Block *left_block(Block *block) {
    // If block is at the start of the arena, there's no left block.
    if (IS_FENCEPOST(block)) return NULL;
    if ((void *) block == (void *) free_list_head) return NULL;

    // Fetch the footer of the potential left block.
    size_t *leftFooter =(size_t*) ((char *)block - 1);

    // Compute the start address of the left block using its footer.
    Block *leftBlock = (Block *)((size_t)block - *leftFooter);

    // Check if the computed address is plausible
    if (!is_plausible_ptr(leftBlock)) return NULL;
    //Double Check
    if (((size_t) leftBlock+leftBlock->size)!=(size_t) block){
        return NULL;
    }
    return leftBlock;
}

// Given a block, this function returns the block physically to its right or NULL if no such block exists.
Block *right_block(Block *block) {
    // Compute the start address of the potential right block.
    if (IS_FENCEPOST(block)) return NULL;
    Block *rightBlock = (Block *)((size_t)block + BLOCK_SIZE(block));

    // Check if the computed address is plausible.
    if (!is_plausible_ptr(rightBlock)) return NULL;
    //Double Check
    size_t *leftFooter =(size_t*) ((char *)rightBlock - 1);
    Block *left_ofright = (Block*)((size_t)rightBlock-*leftFooter);
    if (left_ofright!=block){
        return NULL;
    }
    return rightBlock;
}

void coalesce(void *ptr){
    Block *block = get_block(ptr);
    assert(IS_ALLOCATED(block));
    if (IS_FENCEPOST(block)){
        return;
    }

    // Mark the block as free
    SET_FREE(block);

    Block *leftBlock = left_block(block);
    Block *rightBlock = right_block(block);

    // Step 1: Check for Case 4 - Both left and right blocks are free
    if (leftBlock && !IS_ALLOCATED(leftBlock) && rightBlock && !IS_ALLOCATED(rightBlock)) {
        if (leftBlock->next){
            leftBlock->next->prev = leftBlock->prev;
        }
        if (leftBlock->prev){
            leftBlock->prev->next = leftBlock->next;
        }
        if (rightBlock->next){
            rightBlock->next->prev = rightBlock->prev;
        }
        if (rightBlock->prev){
            rightBlock->prev->next = rightBlock->next;
        }
        leftBlock->size = leftBlock->size + block->size+rightBlock->size;
        *FOOTER(leftBlock) = leftBlock->size;
        block = leftBlock;
    }
    // Step 2: Check for Case 3 - Only left block is free
    else if (leftBlock && !IS_ALLOCATED(leftBlock)) {
        if (leftBlock->next){
            leftBlock->next->prev = leftBlock->prev;
        }
        if (leftBlock->prev){
            leftBlock->prev->next = leftBlock->next;
        }
        leftBlock->size = leftBlock->size + block->size;
        *FOOTER(leftBlock) = leftBlock->size;
        block = leftBlock;
    }
    // Step 3: Check for Case 2 - Only right block is free
    else if (rightBlock && !IS_ALLOCATED(rightBlock)) {
        if (rightBlock->next){
            rightBlock->next->prev = rightBlock->prev;
        }
        if (rightBlock->prev){
            rightBlock->prev->next = rightBlock->next;
        }
        block->size = block->size + rightBlock->size;
        *FOOTER(block) = block->size;
    }
    // Step 4: If none of the above cases, it's Case 1
    else {
        //doing nothing :D
    }
    insert_into_free_list(block);
}

void my_free(void *ptr) {
    if (!ptr) return;
    if (!is_plausible_ptr(ptr)) {
        return;
    }
    coalesce(ptr);
}

void *get_end_of_stack() {
  return __builtin_frame_address(1);
}

void my_gc() {
  void *end_of_stack = get_end_of_stack();

  // TODO
}

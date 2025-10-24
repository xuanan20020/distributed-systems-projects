# 🧩 Custom Memory Allocator
### C | Explicit Free Lists | Constant-Time Coalescing

A high-performance dynamic memory allocator built from scratch in C to replace `malloc`, `free`, and `realloc`.

---

## 🧠 Design Overview
- **Explicit Free Lists:** Maintains a linked list of free blocks to reduce traversal overhead.  
- **Fence Posts:** Adds guard blocks to detect and prevent buffer overflows.  
- **Constant-Time Coalescing:** Merges adjacent free blocks in O(1) using boundary tags.  
- **Multiple Free Lists:** Segregates blocks by size for faster allocation lookups.  
- **Lazy Initialization:** Uses `mmap` on demand to minimize system resource usage.

---

## ⚙️ Key Functions
- `my_malloc(size_t size)` – Allocates memory with free-list management.  
- `my_free(void *ptr)` – Frees and coalesces blocks safely.  
- `insert_into_free_list`, `remove_from_free_list` – Maintain list integrity.  

---

## 🧪 Testing & Benchmarking
Validated through stress tests simulating allocation/deallocation workloads.  
Observed **low fragmentation** and **constant-time merges** across large memory workloads.

---

## 🧠 Insights
- Achieved efficient block management without external libraries.  
- Emphasized **pointer safety**, **address validation**, and **robust debugging** via guard checks.
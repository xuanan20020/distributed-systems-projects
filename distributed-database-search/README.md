# 🌍 Distributed Database & Search
### C | Process-Based Concurrency | Inter-Process Communication

A distributed, multi-node search engine built in C that uses **processes as nodes** for concurrent and fault-tolerant query processing.

---

## 🧩 Overview
- **Parent-Child Architecture:** A parent process spawns child nodes, each managing a partition of the database.  
- **Distributed Query Handling:** Nodes forward queries to peers using a custom `remote_query` protocol.  
- **Shared Memory Setup:** Parent initializes metadata and connection info for all nodes before forking.  
- **Fault-Tolerant Design:** Nodes gracefully signal parent on exit and can reroute queries to available peers.

---

## ⚙️ Technical Details
- **Single-Node Mode:** Simple standalone server for testing and foundation setup.  
- **Multi-Node Mode:** Parallelized search and query forwarding between nodes.  
- **Custom Networking:** Built atop low-level socket programming and Rio-style buffered I/O.  
- **Robust Error Handling:** Prevented query blocking by enforcing carriage returns for consistent parsing.

---

## 🧠 Key Learnings
- Designed a process-driven distributed system without relying on threads or external DBs.  
- Tackled subtle concurrency and I/O edge cases involving incomplete message parsing.  
- Gained deep insights into **inter-process communication**, **signals**, and **system-level debugging**.
# tpcesimbuild Backlog

## Pending

- [ ] **Increase max scale factor from 50,000 to 100,000+ customers**
  The current safety cap (`500 - 50,000`) limits the largest database to ~70 GB allocated. For I/O-intensive perf studies (e.g., NVMe testing) a 100K+ customer option (~140 GB) would be valuable. The cap is hardcoded in the source — raise it and update the documentation sizing table.

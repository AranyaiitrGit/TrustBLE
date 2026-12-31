# Host tests (no board needed)

Run from the repository root.

```bash
python3 -m unittest discover -s tests -v
```

```bash
gcc -Ifirmware/system tests/test_counter_store.c firmware/system/counter_store.c -o /tmp/counter_test && /tmp/counter_test
```

The first checks gateway replay protection, including restarts. The second simulates power cuts while the node stores its counter.

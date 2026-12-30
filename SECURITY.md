# Security

- Screenshots can hold passwords and other private things. Whoever calls this package decides what is captured, kept and sent.
- Reading text happens on the computer. Nothing is sent anywhere.
- The package never uses the network and writes no files by itself. The `shot` example saves only the file you name, and never over another file.
- Windows whose programs forbid pictures are reported as `Protected`; there is no way around it here.
- `native/` is C, because Windows offers the screen only through C. That is why installing needs `--allow-ffi`.
- Blood is pre-alpha, and this package has had no independent security review.

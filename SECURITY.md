# Security policy

## Reporting a problem

If you find a security problem in this project, please open an issue on this repository and describe it
without posting working exploit details or any secrets. I will read it and reply when I can. This is a
personal project, so there is no guaranteed response time.

## Scope

This is a learning project made of header-only simulations. It reads no files, opens no sockets and runs no
untrusted code. The relevant risk is memory safety and denial of service from bad input, which I handle with:

- input validation that throws `std::invalid_argument` instead of looping forever or reading out of bounds,
- the test suite running under AddressSanitizer and UndefinedBehaviorSanitizer in CI,
- static analysis with cppcheck and CodeQL.

I only support the latest commit on `main`.

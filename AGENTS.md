# Kiki engine and host API

- Keep the project lightweight, efficient and easy to maintain.
- Use the simplest practical solution. Question existing assumptions and remove
  unnecessary complexity.
- Prefer existing capabilities over new dependencies and abstractions.
- Avoid speculative features and unnecessary infrastructure.
- **Do not add unsolicited features, safeguards, verification steps or UI copy.**
- Design the host API for eventual PinMAME integration. Follow established
  virtual pinball conventions.
- Keep host-specific behavior outside the emulation core. Emulation must work
  without Gadget, accounts, tracking or private services.
- Respect the user's folder layout. Prefer direct access, streaming and compact
  ROMs. Avoid redundant extraction, copying and hashing.
- Minimize startup time, memory use and disk consumption. Avoid repeating work
  at launch.

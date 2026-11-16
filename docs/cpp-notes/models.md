# Models and the Subsonic interface

- Aggregates: models are plain `struct`s with no constructors. Fields get default member
  initialisers (`bool starred = false;`) so a partly filled struct is still valid.
  See `core/src/apollo/model/models.hpp`, `Song`.
- `std::optional<T>` replaces the old app's `T?`: either holds a value or is empty, no null
  pointers. See `Song::artist`.
- Defaulted comparison: `bool operator==(const Song&) const = default;` makes the compiler
  compare every member in order, the equivalent of a the old app data class. Needs every member
  type to be comparable too.
- Pure virtual interface: `SubsonicApi` declares methods `= 0` so it cannot be instantiated;
  implementations (the real client, the test fake) override them. See
  `core/src/apollo/api/subsonic_api.hpp`.
- Virtual destructor: `virtual ~SubsonicApi() = default;` lets `delete` through a base
  pointer (or a `unique_ptr<SubsonicApi>`) destroy the derived object correctly.
- Non-pure virtuals as defaults: `getPlaylists()` and friends have a body that throws, so an
  implementation only overrides what it supports. `[[noreturn]]` tells the compiler the
  helper never returns, so no return value is needed.
- `override` on every overriding method makes the compiler reject a signature typo. See
  `core/tests/fake_subsonic_api.hpp`.
- `const std::string&` parameters avoid copying strings on every call.
- Public state in tests: the fake exposes public members (`calls`, `failing`) so a test
  can arrange and inspect it directly.
- Inherited constructors: `struct ApiError : std::runtime_error { using std::runtime_error::runtime_error; };`
  gives `ApiError` every constructor of its base, so `ApiError{"message"}` works with no code
  (`core/src/apollo/error.hpp`).

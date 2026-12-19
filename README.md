# A shared library for Meta's source control filesystem tools (EdenFS and Watchman)
This contains various utility libraries common between EdenFS and Watchman as
well as utilities for clients of EdenFS or Watchman.

See https://github.com/facebook/sapling for more details on EdenFS
and https://facebook.github.io/watchman/ for more details on Watchman.

## Requirements
This library is cross platform supporting Windows, Linux and macOS.

## Building with CMake

CMake looks for installed Meta libraries first. It fetches missing ones as
of the edencommon commit time. Source archives use the shipped pins where
available. Pass `-DFB_FETCH_AS_OF=OFF` to use those pins in a checkout too.

To install edencommon, install Folly first. Telemetry also requires installed
copies of fbthrift and fb303 unless you pass `-DEDENCOMMON_BUILD_TELEMETRY=OFF`.
When CMake builds any of these dependencies from source, their targets are
local to the build tree and edencommon skips its install rules.

Link `edencommon::edencommon_logging` for structured events and
`NullStructuredLogger` even with telemetry disabled. The full
`edencommon::edencommon_telemetry` target includes this library.

## Contributing

See the [CONTRIBUTING](CONTRIBUTING.md) file for how to help out.

## License

See [LICENSE](LICENSE).

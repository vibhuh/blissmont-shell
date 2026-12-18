// services/EngineTarget.hpp — where the engine's Session address comes from.
//
// The target used to be a default argument baked into PosEngineBridge::connectToEngine, and
// RUN.md told anyone pointing the shell at another box to "change that default and rebuild".
// A till that can only be re-aimed by a C++ edit cannot be moved between a counter and a test
// rig, and the integration suite already had to invent its own variable to do it.
//
// Resolution order, most explicit first:
//   1. --engine <host:port>  /  --engine=<host:port>   (one run, one address)
//   2. $BLISSMONT_ENGINE_TARGET                        (the variable the integration suite
//                                                       already uses — one name, not two)
//   3. localhost:50080                                 (unchanged default: the engine runs on
//                                                       the same box as the shell)
//
// A pure function over (args, env) rather than a reader of the real environment, so the order
// and the parsing are unit-tested without touching the process.
#pragma once

#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace blissmont::services {

// The default when nothing says otherwise. Not a literal scattered over the code.
inline constexpr char kDefaultEngineTarget[] = "localhost:50080";
// The environment variable the integration suite already reads.
inline constexpr char kEngineTargetEnvVar[] = "BLISSMONT_ENGINE_TARGET";

[[nodiscard]] QString resolveEngineTarget(const QStringList& args,
                                          const QProcessEnvironment& env);

}  // namespace blissmont::services

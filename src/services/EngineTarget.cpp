// services/EngineTarget.cpp — see EngineTarget.hpp.
#include "services/EngineTarget.hpp"

namespace blissmont::services {
namespace {

constexpr QLatin1StringView kFlag{"--engine"};

// A target is only accepted if it is non-empty after trimming. An empty --engine (or an
// exported but empty variable) falls through to the next source rather than configuring the
// shell to dial nothing: an empty gRPC target fails at the channel with a message about a URI,
// which is a long way from "the flag you passed had no value".
QString sanitize(const QString& value) { return value.trimmed(); }

}  // namespace

QString resolveEngineTarget(const QStringList& args, const QProcessEnvironment& env) {
    for (qsizetype i = 0; i < args.size(); ++i) {
        const QString& arg = args.at(i);
        if (arg.startsWith(kFlag + QLatin1Char('='))) {
            const QString value = sanitize(arg.mid(kFlag.size() + 1));
            if (!value.isEmpty()) return value;
        } else if (arg == kFlag && i + 1 < args.size()) {
            const QString value = sanitize(args.at(i + 1));
            if (!value.isEmpty()) return value;
        }
    }
    const QString fromEnv = sanitize(env.value(QLatin1StringView(kEngineTargetEnvVar)));
    if (!fromEnv.isEmpty()) return fromEnv;
    return QLatin1StringView(kDefaultEngineTarget);
}

}  // namespace blissmont::services

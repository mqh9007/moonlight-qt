#pragma once

#include <QRegularExpression>
#include <QString>
#include <QVersionNumber>

namespace VersionUtils {

inline QVersionNumber parseNumeric(const QString& text)
{
    const QString version = text.trimmed();
#if QT_VERSION >= QT_VERSION_CHECK(6, 4, 0)
    qsizetype suffixIndex = 0;
#else
    int suffixIndex = 0;
#endif
    const QVersionNumber parsed = QVersionNumber::fromString(version, &suffixIndex);
    return suffixIndex == version.size() ? parsed : QVersionNumber();
}

inline QVersionNumber parseRelease(QString version)
{
    version = version.trimmed();
    if (version.startsWith('v') || version.startsWith('V')) {
        version.remove(0, 1);
    }
    const int metadata = version.indexOf('+');
    if (metadata >= 0) {
        version.truncate(metadata);
    }

    static const QRegularExpression numberedFork(
        QStringLiteral("^(\\d+\\.\\d+\\.\\d+)-mqh-([1-9][0-9]*)$"));
    const auto match = numberedFork.match(version);
    if (match.hasMatch()) {
        return parseNumeric(match.captured(1) + QLatin1Char('.') + match.captured(2));
    }

    const int prerelease = version.indexOf('-');
    if (prerelease >= 0) {
        version.truncate(prerelease);
    }
    return parseNumeric(version);
}

// Preserve the existing rule that absent trailing segments are zero.
inline int compare(const QVersionNumber& lhs, const QVersionNumber& rhs)
{
    return QVersionNumber::compare(lhs.normalized(), rhs.normalized());
}

} // namespace VersionUtils

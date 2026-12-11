#pragma once

#include <QString>

#include <cstdint>

namespace mediaelch {

enum class RenameResult : int8_t
{
    Failed,
    Success
};

enum class RenameOperation : int8_t
{
    CreateDir,
    Move,
    Rename
};

class RenameResultHandler
{
public:
    virtual ~RenameResultHandler() = default;

    virtual int addResult(const QString& oldFileName, const QString& newFileName, RenameOperation kind) = 0;
    virtual void updateResultStatus(int entry, RenameResult result) = 0;
    virtual void appendMessage(QString text) = 0;
};

} // namespace mediaelch

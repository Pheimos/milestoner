#ifndef MILESTONER_UI_TEXTS_H
#define MILESTONER_UI_TEXTS_H

#include "storage/write_result.h"

#include <QString>

namespace milestoner::ui {

// The sentence a window shows for the result of a write; Ok gives an empty string.
QString errorText(storage::WriteStatus status);

// The sentence for a failed statement: errorText(WriteStatus::Failed).
QString storeFailedText();

// A point in time (seconds since the epoch, UTC) in local time, as "2 Dec 2026, 22:10".
QString formatCreated(qint64 secondsSinceEpoch);

} // namespace milestoner::ui

#endif // MILESTONER_UI_TEXTS_H

// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Eli Linares
// Disk Control: created by Eli Linares for https://deepinenespañol.org/ - https://realact.net
#pragma once
#include "largefiles.h"

struct DuplicateOptions
{
    QByteArray root;
    qint64 minSize = 1LL << 20;
    bool includeHidden = false;
    bool sameFileSystem = true;
    QList<QByteArray> exclude;
};

struct DuplicateGroup
{
    qint64 size = 0;           // size of each copy
    QByteArray hash;           // SHA-256 of the content
    QVector<FoundFile> files;  // two or more files with identical content
    qint64 wasted() const { return size * qMax(0, int(files.size()) - 1); }
};

// Files are compared by size, then by a hash of their first and last 64 KiB, then
// by a SHA-256 of all their content. Hard links to the same file are not
// duplicates (removing one frees nothing) and count once. Most wasted space first.
QVector<DuplicateGroup> findDuplicates(const DuplicateOptions &o, const CancelFlag *cancel = nullptr,
                                       std::atomic<qint64> *filesSeen = nullptr,
                                       std::atomic<qint64> *bytesHashed = nullptr);

// SHA-256 of a file's content, or empty if it cannot be read or no longer matches id.
// partial: only the first and last 64 KiB.
QByteArray hashFile(const QByteArray &path, const FileId &id, bool partial, const CancelFlag *cancel = nullptr,
                    std::atomic<qint64> *bytesHashed = nullptr);

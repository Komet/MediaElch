# Database

__Status__: Early draft, mostly to keep links; last updated 2022-12-22

This document describes MediaElch's SQLite database handling.

## Storage type limitations

We use `QByteArray` for some paths and NFO content.  SQLite stores these as BLOBs
even though the columns are declared as `TEXT`.  If we used `QString` to look up
one of these paths, we wouldn't find it.

We use `QDateTime` for `movies.lastModified`, even though the column is declared
as `INTEGER`.

## References

 - https://doc.qt.io/qt-5/sql-connecting.html
 - https://sqlite.org/index.html

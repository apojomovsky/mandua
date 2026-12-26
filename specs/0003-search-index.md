# 0003: Rebuildable full-text search index

Status: accepted. The finder looks for words in another way, see
[spec 0022](0022-finder.md).

## Acceptance criteria

1. Note files remain authoritative. The SQLite database is a disposable cache
   and is never needed to recover note content.
2. Refresh updates the index from the current Markdown store within a SQLite
   transaction, reading only notes whose size or modification time changed, or
   which were written within the last two seconds. If a read or database
   operation fails, the previous committed index remains available and the
   error is surfaced.
3. Search matches a literal phrase using SQLite FTS5's Unicode tokenizer,
   case-insensitively and without requiring users to write FTS query syntax.
   The last word of the phrase also matches as a prefix.
   Results are sorted note identifiers; an empty phrase returns no results.
4. External note additions, edits and removals are reflected after refresh.
   The development CLI refreshes before each search. Concurrent external writes
   are not coordinated; if a note disappears while being indexed, refresh
   fails rather than committing a partial index.
5. A corrupted or inaccessible database produces an error; it is not silently
   deleted. Users may remove the cache themselves and rebuild it.
6. Markdown and index data are plaintext; the index must not be mistaken for
   encrypted storage.
7. A program that replaces a note while preserving both its size and an older
   modification time goes unnoticed until the cache is removed.
8. An index with an older layout is discarded and rebuilt.
9. With 10,000 notes already indexed, starting a search takes under 100 ms. The
   first build is not covered by this budget.

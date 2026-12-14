from functools import lru_cache
import os
import re
import sqlite3
import threading

try:
    from wordfreq import zipf_frequency
except ImportError:
    zipf_frequency = None

DB_PATH = os.path.join(os.path.dirname(__file__), "stardict.db")
_thread_local = threading.local()


def _get_connection() -> sqlite3.Connection | None:
    if not os.path.exists(DB_PATH):
        return None
    conn = getattr(_thread_local, "conn", None)
    if conn is None:
        conn = sqlite3.connect(f"file:{DB_PATH}?mode=ro", uri=True, check_same_thread=False)
        _thread_local.conn = conn
    return conn


@lru_cache(maxsize=65536)
def lookup_word(lemma: str) -> str:
    """
    Looks up a lemmatized word or phrase in the local SQLite dictionary (ECDICT)
    using a thread-local connection and in-memory LRU cache.
    """
    if not lemma:
        return "生词"

    conn = _get_connection()
    if conn is not None:
        try:
            cursor = conn.cursor()
            cursor.execute("SELECT translation FROM stardict WHERE word = ? COLLATE NOCASE", (lemma,))
            row = cursor.fetchone()

            if row and row[0]:
                translation = row[0]
                brief_trans = translation.split("\\n")[0].strip()

                # Put part of speech at the end: "n. 翻译" -> "翻译 n."
                pos_match = re.match(r"^([a-z]{1,4}\.)\s*(.+)$", brief_trans, flags=re.IGNORECASE)
                if pos_match:
                    brief_trans = f"{pos_match.group(2)} {pos_match.group(1)}"

                if len(brief_trans) > 15:
                    brief_trans = brief_trans[:15] + "..."
                return brief_trans
        except sqlite3.Error:
            pass

    return "生词"


def is_hard_word(lemma: str, pos: str) -> bool:
    """
    Determines if a word is considered 'hard'.
    Uses zipf_frequency from wordfreq (score 0 to 8).
    Score >= 4.3 roughly matches top 2000-3000 common words (barrier-free).
    """
    del pos
    if not lemma:
        return False

    lemma_lower = lemma.lower()

    # Skip non-alphabetical tokens (punctuation, numbers, etc)
    if not re.match(r"^[a-z]+$", lemma_lower):
        return False

    if zipf_frequency is not None:
        freq = zipf_frequency(lemma_lower, "en")
        return freq < 4.3

    # Fallback if wordfreq is not installed yet
    return len(lemma_lower) >= 7

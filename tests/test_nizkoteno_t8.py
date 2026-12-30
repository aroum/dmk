"""Host checks for the grouped Russian dictionary and candidate ranking."""

import ctypes
import gzip
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

MODULE = Path(__file__).resolve().parents[1] / "keyboards/nizkoteno/modules/t8"
ALPHABET = " абвгдежзийклмнопрстуфхцчшщъыьэюя"
GROUPS = "иаеорстн"
Word = ctypes.c_uint8 * 25
Scores = ctypes.c_int8 * len(ALPHABET)


class NizkotenoT8Test(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        work = Path(directory.name)
        dictionary = work / "words.gz"
        with gzip.open(dictionary, "wt", encoding="utf-8") as file:
            file.write(
                "word=домик,f=104\nword=поле,f=144\nword=полк,f=142\n"
                "word=мой,f=170\n bigram=пот,f=64\nword=рот,f=100\nword=пот,f=99\n"
            )
        subprocess.run(
            [sys.executable, MODULE / "export_dictionary.py", dictionary, work / "nizkoteno_t8_data.h",
             "--words", "400000"],
            check=True,
            capture_output=True,
        )
        library = work / "t8.so"
        subprocess.run(
            [os.environ.get("CC", "cc"), "-shared", "-fPIC", "-std=c11", "-Wall", "-Wextra", "-Werror",
             "-I", work, MODULE / "predict.c", "-o", library],
            check=True,
        )
        cls.predict_word = ctypes.CDLL(str(library)).t8_predict
        cls.predict_word.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p,
                                     ctypes.POINTER(ctypes.c_int8), ctypes.POINTER(ctypes.c_uint8)]
        cls.predict_word.restype = None

    def predict(self, buttons, previous="", scores=None):
        groups = bytes(GROUPS.index(button) for button in buttons)
        context = bytes(ALPHABET.index(letter) for letter in previous)
        output = Word()
        self.predict_word(groups, len(groups), context, scores, output)
        return "".join(ALPHABET[letter] for letter in output if letter)

    def test_exact_lookup_does_not_correct_wrong_group(self):
        self.assertEqual(self.predict("ооаин"), "домик")
        self.assertEqual(self.predict("оааин"), "")

    def test_common_words_have_distinct_sequences(self):
        self.assertEqual(self.predict("роие"), "поле")
        self.assertEqual(self.predict("роин"), "полк")

    def test_context_breaks_dictionary_collision(self):
        self.assertEqual(self.predict("рот"), "рот")
        self.assertEqual(self.predict("рот", previous="мой"), "пот")
        scores = Scores()
        scores[ALPHABET.index("п")] = 5
        self.assertEqual(self.predict("рот", scores=scores), "пот")

    def test_unknown_short_sequence_has_no_candidate(self):
        self.assertEqual(self.predict("оо"), "")

"""Host checks for the Nizkoteno model exporter and inference."""
import ctypes
import gzip
from itertools import islice, product
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest

MODULE = Path(__file__).resolve().parents[1] / "keyboards/nizkoteno/modules/language_model"
Word = ctypes.c_uint8 * 25


def encode(word):
    return Word(*(ord(letter) - ord("а") + 1 for letter in word))


def decode(word):
    return "".join(chr(ord("а") + letter - 1) for letter in word if letter)


class Input(ctypes.Structure):
    _fields_ = [("text", Word), ("previous", Word), ("complete", ctypes.c_bool), ("correct", ctypes.c_bool)]


class Output(ctypes.Structure):
    _fields_ = [("completion", Word), ("correction", Word)]


class ModelTiming(ctypes.Structure):
    _fields_ = [("complete_us", ctypes.c_uint32), ("correct_us", ctypes.c_uint32)]


Clock = ctypes.CFUNCTYPE(ctypes.c_uint32)


def compile_model(work, dictionary, count):
    subprocess.run(
        [sys.executable, MODULE / "export_model.py", dictionary, work / "nizkoteno_model_data.h",
         "--words", str(count)],
        check=True,
        capture_output=True,
    )
    library = work / "model.so"
    subprocess.run(
        [os.environ.get("CC", "cc"), "-shared", "-fPIC", "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", work,
         MODULE / "model.c", "-o", library],
        check=True,
        capture_output=True,
    )
    model = ctypes.CDLL(str(library))
    model.nizkoteno_predict.argtypes = [ctypes.POINTER(Input), ctypes.POINTER(Output)]
    model.nizkoteno_predict.restype = None
    return model


class NizkotenoModelTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        directory = tempfile.TemporaryDirectory()
        cls.addClassCleanup(directory.cleanup)
        work = Path(directory.name)
        dictionary = work / "words.gz"
        with gzip.open(dictionary, "wt", encoding="utf-8") as output:
            output.write(
                "word=мой,f=170\n"
                " bigram=привет,f=64\n"
                "word=привет,f=133\n"
                "word=приветствие,f=140\n"
                "word=превед,f=1\n"
                "word=приветик,f=1\n"
                "word=ёлка,f=120\n"
                "word=елка,f=125\n"
                "word=язык,f=155\n"
            )
        cls.model = compile_model(work, dictionary, 5)
        cls.model.nizkoteno_predict_timed.argtypes = [
            ctypes.POINTER(Input), ctypes.POINTER(Output), ctypes.POINTER(ModelTiming), Clock
        ]
        cls.model.nizkoteno_predict_timed.restype = None
        for name in ("nizkoteno_letter", "nizkoteno_hid"):
            function = getattr(cls.model, name)
            function.argtypes = [ctypes.c_uint8]
            function.restype = ctypes.c_uint8

    def predict(self, text, previous="", complete=True, correct=True):
        request = Input(encode(text), encode(previous), complete, correct)
        answer = Output()
        self.model.nizkoteno_predict(ctypes.byref(request), ctypes.byref(answer))
        return decode(answer.completion), decode(answer.correction)

    def test_ytsuken_hid_mapping(self):
        row = {20: "й", 26: "ц", 8: "у", 21: "к", 23: "е", 28: "н", 24: "г", 12: "ш",
               18: "щ", 19: "з", 47: "х", 48: "ъ", 4: "ф", 22: "ы", 7: "в", 9: "а",
               10: "п", 11: "р", 13: "о", 14: "л", 15: "д", 51: "ж", 52: "э", 29: "я",
               27: "ч", 6: "с", 25: "м", 5: "и", 17: "т", 16: "ь", 54: "б", 55: "ю"}
        for hid, letter in row.items():
            self.assertEqual(self.model.nizkoteno_letter(hid), encode(letter)[0])
            self.assertEqual(self.model.nizkoteno_hid(encode(letter)[0]), hid)
        self.assertEqual(self.model.nizkoteno_letter(53), encode("е")[0])

    def test_bigram_prefers_context(self):
        self.assertEqual(self.predict("прив")[0], "приветствие")
        self.assertEqual(self.predict("прив", "мой")[0], "привет")
        self.assertEqual(self.predict("пр")[0], "приветствие")
        self.assertEqual(self.predict("пр", "мой")[0], "привет")

    def test_edits_and_known_word_guard(self):
        for typo in ("привте", "првиет", "привт", "приввет", "приветб", "ппривет"):
            with self.subTest(typo=typo):
                self.assertEqual(self.predict(typo)[1], "привет")
        self.assertEqual(self.predict("превед")[1], "")
        self.assertEqual(self.predict("приветик")[1], "")
        self.assertEqual(self.predict("привет")[1], "")

    def test_four_letter_transposition_breaks_both_anchors(self):
        self.assertEqual(self.predict("яызк")[1], "язык")

    def test_independent_switches_and_normalization(self):
        self.assertEqual(self.predict("ел", correct=False), ("елка", ""))
        self.assertEqual(self.predict("привт", correct=False)[1], "")
        self.assertEqual(self.predict("прив", complete=False)[0], "")

    def test_search_timings_do_not_include_the_other_search(self):
        request = Input(encode("привт"), encode("мой"), True, True)
        answer = Output()
        timing = ModelTiming()
        timestamps = iter([0xFFFFFFFE, 3, 10, 23])
        clock = Clock(lambda: next(timestamps))
        self.model.nizkoteno_predict_timed(ctypes.byref(request), ctypes.byref(answer), ctypes.byref(timing), clock)
        self.assertEqual((timing.complete_us, timing.correct_us), (12, 18))
        self.assertEqual((decode(answer.completion), decode(answer.correction)), self.predict("привт", "мой"))


class WideDictionaryTest(unittest.TestCase):
    def test_completion_and_correction_above_16_bit_word_ids(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            dictionary = work / "words.gz"
            letters = "".join(chr(ord("а") + i) for i in range(32))
            with gzip.open(dictionary, "wt", encoding="utf-8") as file:
                file.writelines(f"word=а{''.join(tail)},f=1\n"
                                for tail in islice(product(letters, repeat=4), 65536))
                # All three contextual words sort after the 65,536 filler entries.
                file.write("word=мой,f=170\n bigram=привет,f=64\n"
                           "word=привет,f=133\nword=приветствие,f=140\n")
            model = compile_model(work, dictionary, 65539)
            for typed, previous, completion, correction in (
                ("пр", "", "приветствие", ""),
                ("пр", "мой", "привет", ""),
                ("прив", "мой", "привет", ""),
                ("ппривет", "мой", "", "привет"),
            ):
                with self.subTest(typed=typed, previous=previous):
                    request = Input(encode(typed), encode(previous), True, True)
                    answer = Output()
                    model.nizkoteno_predict(ctypes.byref(request), ctypes.byref(answer))
                    self.assertEqual((decode(answer.completion), decode(answer.correction)), (completion, correction))


class S2EngineTest(unittest.TestCase):
    def test_s2_export_and_256_wide_feed_forward_step(self):
        with tempfile.TemporaryDirectory() as directory:
            work = Path(directory)
            weights = work / "s2.mks2"
            sizes = [43 * 96, *([96, *([96 * 96] * 4), 96, *([96 * 256] * 3)] * 6), 96]
            weights.write_bytes(
                struct.pack("<4s4BHHf", b"MKS2", 43, 96, 6, 6, 256, 64, 100)
                + b"".join(struct.pack("<f", 1) + bytes(size) for size in sizes)
            )
            subprocess.run(
                [sys.executable, MODULE / "export_s1_header.py", "s2", weights,
                 work / "nizkoteno_neural_weights.h"],
                check=True, capture_output=True,
            )
            (work / "fixture.c").write_text(
                '#include <math.h>\n'
                '#include "s1_engine.h"\n'
                '#include "nizkoteno_neural_weights.h"\n'
                'int main(void) {\n'
                '    float output[MS_SYMBOLS];\n'
                '    if (!ms_open(nizkoteno_neural_weights)) return 1;\n'
                '    ms_step(34, output);\n'
                '    ms_step(1, output);\n'
                '    return !(ms_length() == 2 && fabsf(output[15] + logf(MS_SYMBOLS)) < 0.0001f);\n'
                '}\n'
            )
            executable = work / "fixture"
            subprocess.run(
                [os.environ.get("CC", "cc"), "-std=c11", "-Wall", "-Wextra", "-Werror",
                 "-DNIZKOTENO_RUSSIAN_S2", "-I", work, "-I", MODULE, work / "fixture.c",
                 MODULE / "s1_engine.c", "-o", executable, "-lm"],
                check=True, capture_output=True,
            )
            subprocess.run([executable], check=True, timeout=5)

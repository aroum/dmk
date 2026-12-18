# HHKB Studio English typing assistance

The [Halo inference engine and typo rules](https://github.com/narasim-teja/halo/tree/197ccdf4cb75ca472892194ec503da7a52685701/makes_sense/firmware) use the accompanying Halo License. The weights and source word list come from [makes-sense/keyboard-36kb](https://huggingface.co/makes-sense/keyboard-36kb/tree/f0d393261beae7d8d9214c6830b83f1c7a862eb0/packed) under Apache 2.0. The DMK adapter uses the repository's MIT license.

`student.bin` is the pinned `packed/student.bin`. Generate `words.bin` with `python3 pack_words.py words.txt words.bin` using the pinned `packed/words.txt`. The packing step keeps ASCII lowercase words of 2–20 letters. The binary starts with 27 little-endian offsets into the front-coded dictionary, one for each first-letter bucket and one end offset.

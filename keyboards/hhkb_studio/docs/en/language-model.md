**Language:** English | [Русский](../ru/language-model.md)

# HHKB Studio language model

> [!WARNING]
> English only. Use an English QWERTY layout. Typo correction uses a dictionary of about 15,000 English words.

HHKB Studio uses the makes-sense character-level English model for two typing features. The model runs on the keyboard, and both features work without a host app or network connection.

## Enable the features

Use a [firmware build with the language model](build.md#optional-english-language-model) for your ANSI or JIS keyboard. The separate model images run at 80 MHz. Open **Studio → Language Model** in VIA or DIA. Both switches default to off, work independently, and save their state in DMK flash. In DIA demo mode, the switches preview the settings.

The firmware sees the keyboard's resolved keycodes. Host-side layout remapping happens after that.

## English autocomplete on Tab

Type a partial word, pause briefly, and press **Tab** to insert the available suffix. For example, `tomo` followed by **Tab** inserts `rrow` to make `tomorrow`. The firmware appends the suffix at the cursor.

**Tab** retains its usual behavior if the suggestion is unavailable, the input context has changed, or a modifier is active. **Shift+Tab** remains available for backward navigation.

## English typo correction on Space

Press **Space** at the end of a word. The firmware keeps words already in the dictionary. For an unlisted lowercase word it tracked from the beginning, it looks for listed words with the same first letter and a single edit. The edit can be a missing, extra, or substituted letter, or a swap of two adjacent letters.

The model scores the typed word and its candidates in context. A confident correction rewrites the affected suffix and then sends the space. For example, type `this is teh`, give the model time to score it, then press **Space** to get `this is the`.

**Space** retains its usual behavior if the model has no confident correction ready, the context or output destination changed, or the output queue has insufficient room. The packed Studio dictionary contains lowercase ASCII words of 2–20 letters.

## Upstream files and licenses

- The model card describes the upstream features, training, and benchmarks. [makes-sense/keyboard-36kb on Hugging Face](https://huggingface.co/makes-sense/keyboard-36kb)
- The upstream demo shows the model and its typing features in the browser. [makes-sense/keyboard on Hugging Face Spaces](https://huggingface.co/spaces/makes-sense/keyboard)
- Studio uses `packed/student.bin` and repacks `packed/words.txt` from the pinned model revision. Both use Apache 2.0. [Pinned weights and word list](https://huggingface.co/makes-sense/keyboard-36kb/tree/f0d393261beae7d8d9214c6830b83f1c7a862eb0/packed) · [Apache 2.0](../../platform/completion/APACHE-2.0.txt)
- The inference engine and typo scoring rules come from Halo. The DMK adapter uses MIT. [Pinned Halo source](https://github.com/narasim-teja/halo/tree/197ccdf4cb75ca472892194ec503da7a52685701/makes_sense/firmware) · [Halo License](../../platform/completion/LICENSE) · [DMK MIT License](../../../../LICENSE)

Include the Halo and Apache 2.0 license texts when distributing a firmware image with the model. The model build artifacts include both.

# Nizkoteno T8 layout

Select Russian ЙЦУКЕН on the host. Tap one key per letter, then tap Fn2 to commit the predicted word and a space.

| Row | Column 1 | Column 2 | Column 3 | Column 4 | Column 5 |
| --- | --- | --- | --- | --- | --- |
| Top | ИЛЪЭ | АЖМЧ | ЕВФЩ | ОДХШ | |
| Middle | РПЫЬ | СБЗЯ | ТГУЮ | НЙКЦ | |
| Bottom | | | | Fn1 | Fn2 |

For «домик», tap the keys headed **О О А И Н**. The buffer holds up to 24 letters. Dictionary export replaces Ё with Е. If the dictionary finds no match, T8 emits the first letter of each tapped group. Frequencies, bigrams and the S1 model rank matching words.

| Control | Tap | Hold |
| --- | --- | --- |
| Fn1 | Remove the last buffered key, or send Backspace if empty | Navigation layer |
| Fn2 | Commit the word and send Space | Left Shift |
| Fn1 + Fn2 | Clear the buffer and send Tab | |

Navigation puts Left, Down, Up and Right on the top row. The middle row has one-shot GUI, Alt and Ctrl, then Esc. T8 has no number or punctuation layer.

See [build flags](build.md#nizkoteno-layouts) and [data licensing](t8-licensing.md).

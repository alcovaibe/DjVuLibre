# Selections in DjVuLibre master2

Install the tools together. The helper uses Python 3.8+ and the local
`djvused` executable. It reads paths on disk. No network service is involved.

## Locate a passage and highlight it

```sh
djvu-select.py locate book.djvu --page 2 --line 2 --word 3
djvu-select.py highlight book.djvu marked.djvu --page 2 --line 2-3 --comment "Check this"
```

All positions are one-based. Page means the physical page. Read lines in
depth-first order as stored, including headings and footers. The program
does not guess reading direction from coordinates. Use `--column 2` to
count lines only inside the second explicit column. Choose a line range
or a word range on one line. An absent level or out-of-range index fails.
Each selected line gets its own rectangle. Adjacent words on a line share
the union of their bounds. JSON coordinates use unrotated original pixels,
with the origin at the lower left.

Edits run on a private copy. The tool reopens the result to compare the
requested annotation forms and original OCR before publishing it with a
non-replacing hard link on the destination filesystem. Choose a fresh
filename. To edit an indirect document first use `djvmcvt -b` to bundle it.
A highlight is a page-local map area. Its appearance depends on the viewer.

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

## Inspect and edit a page

```sh
djvu-select.py view marked.djvu --page 2
djvu-select.py list marked.djvu --page 2
djvu-select.py edit marked.djvu edited.djvu --page 2 --id 1 --comment "Reviewed" --color '#88CCFF' --opacity 35
djvu-select.py remove edited.djvu removed.djvu --page 2 --id 1
djvu-select.py highlight book.djvu area.djvu --page 2 --rect 456,4223,689,84
```

The optional **view** command uses Python Tk and `ddjvu`. Enter a page
and press **Go**. Drag a rectangle even without OCR, or choose **Word**
or **Line** and click or drag between text zones. **Locate** also accepts
the numbers and ranges above. The blue outline marks the selection.
Enter a comment, color and opacity, then choose **Add and save as**.
Pick a saved highlight in the list to update or delete it. Each successful
edit opens the new file in the same window. Undo by reopening the previous
copy. The preview approximates opacity with a stipple pattern.

The list contains only page-local rectangular highlights with an empty
link target. IDs start at one and can change after deletion. Reread the
list after edits. Links, shared annotations and other forms are outside
the editor. The original viewer in the separate DjView project is unchanged.

## Bookmark a selection

Choose **Word** or **Line**, drag across OCR zones, then check the
prefilled **Bookmark title**. Edit the text and click **Add bookmark
and save as**. The window appends a top-level entry to the embedded
outline. A typed title also works on a page without OCR.

```sh
djvu-select.py bookmark book.djvu new.djvu --page 2 --line 2 --word 2-3
djvu-select.py bookmark new.djvu nested.djvu --page 2 --title "Introduction" --parent 1.2
djvused -u -e print-outline nested.djvu
```

The optional parent is a one-based path through the existing outline.
For example, `1.2` means the second child of the first top-level item.
An absent parent fails. The destination is the physical page (`#2`
here), without a file path or a precise scroll position. Moving the
book keeps the link. A later page reorder may need new page targets.
The editor checks both the saved outline and the local annotations.

## Export an image region

```sh
djvu-select.py crop book.djvu area.ppm --page 2 --rect 456,4223,689,84,ef2929
djvu-select.py crop book.djvu word.ppm --page 2 --line 2 --word 3
djvu-select.py crop book.djvu top.ppm --page 2 --rect 456,371,689,84 --top
```

All three commands extract the same 689×84 region from the Russian manual.
For a DjView link, copy the numeric page and the value of the highlight
parameter. The optional final RGB color is ignored. The tool does not
fetch the URL. The default origin is the lower left. Use `--top` for
a top-left origin. Coordinates are always measured on the original
unrotated page, before any viewer zoom.

In the window, select text or drag a box, then click **Export region as
PPM**. The output covers the bounding rectangle of all selected zones,
including spaces between them. The program maps it to display orientation
and calls `ddjvu -1 -segment` to render only the required native pixels.
A quarter turn swaps width and height. The output excludes highlights
and annotations. For scaled crops see [ddjvu examples](document-tools.md#crop-a-page--28).

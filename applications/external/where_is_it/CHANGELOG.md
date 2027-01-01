# Changelog

## 1.3

- Raise the list limit to 1000 items; the file is now read line by
  line instead of into one big buffer, to stay within the app heap.

## 1.2

- Raise the list limit from 300 to 600 items.

## 1.1

- Fix overlapping text: the letter in Search by letter is now drawn
  with a font that has letters, the list counter sits in its own
  footer line, long names are trimmed to the screen width, and the
  detail screen no longer draws the footer over the location.

## 1.0

- First release: browse and letter-search a home inventory list
  (`apps_data/where_is_it/items.txt`, created with examples on first
  run), item detail screen with location, up to 300 items sorted
  alphabetically.

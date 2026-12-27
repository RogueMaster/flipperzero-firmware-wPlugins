// CSS cannot keep a small word off a line's end, and `text-wrap: pretty` leaves most runts, a paragraph's lone last words:
// the spaces are made non-breaking here, so the Markdown stays free of invisible characters.
// https://24ways.org/2013/run-ragged/

const blocks = "p, li, dd, td";
const nonBreaking = "\u00a0";

const smallWord =
  /(?<=^|[\s(])(a|an|and|as|at|but|by|for|from|if|in|into|is|it|its|no|not|of|on|or|so|the|to|with)\s+(?=\S|$)/gi;
const runt = /\s+(?=\S+\s*$)/;

function texts(block) {
  const walker = document.createTreeWalker(block, NodeFilter.SHOW_TEXT, {
    acceptNode: (text) =>
      text.parentElement.closest(`${blocks}, pre, code`) === block ? NodeFilter.FILTER_ACCEPT : NodeFilter.FILTER_REJECT,
  });
  const found = [];

  while (walker.nextNode()) {
    found.push(walker.currentNode);
  }

  return found;
}

function bind(block) {
  const found = texts(block);

  for (const text of found) {
    text.data = text.data.replace(smallWord, `$1${nonBreaking}`);
  }

  const last = found.at(-1);

  if (last) {
    last.data = last.data.replace(runt, nonBreaking);
  }
}

// Instant navigation swaps the page with no reload, and `document$` tells of each one.
// https://zensical.org/docs/customization/#additional-javascript
document$.subscribe(() => {
  document.querySelector(".md-content")?.querySelectorAll(blocks).forEach(bind);
});

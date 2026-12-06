// SPDX-License-Identifier: GPL-2.0-or-later
// Draws the guides' Mermaid diagrams on the user-guide website (DOC-64), as
// GitHub draws them. MkDocs leaves each ```mermaid block as code; this
// replaces it with the drawing. The site's only resource from elsewhere:
// Mermaid itself, at the version below (docs/develop/documentation.md).
import mermaid from 'https://cdn.jsdelivr.net/npm/mermaid@12.4.1/dist/mermaid.esm.min.mjs';

const dark = window.matchMedia && window.matchMedia('(prefers-color-scheme: dark)').matches;
mermaid.initialize({ startOnLoad: false, theme: dark ? 'dark' : 'default', securityLevel: 'strict' });
const blocks = [...document.querySelectorAll('pre > code.language-mermaid')];
for (const code of blocks) {
  const drawing = document.createElement('div');
  drawing.className = 'mermaid';
  drawing.textContent = code.textContent;
  code.parentElement.replaceWith(drawing);
}
if (blocks.length) {
  await mermaid.run({ querySelector: 'div.mermaid' });
}

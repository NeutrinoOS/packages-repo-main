# Graphical browser

`browser.elf` is a deliberately small graphical web browser for Neutrino. It
supports HTTP and certificate-verified HTTPS, redirects, a URL bar, links,
mouse-wheel and keyboard scrolling, and a compact HTML/CSS renderer. The
renderer is split into HTML parsing, CSS cascading, and layout/painting
modules. It recognizes headings, semantic containers, paragraphs, links,
lists, inline code, preformatted text, block quotes, buttons, basic table cells, horizontal
rules, line breaks, labels, checkboxes, basic GET forms, text/password fields,
submit controls, and images. Inline anchors participate in surrounding text
flow instead of becoming separate block rows. PNG, JPEG, GIF, and WebP
images are decoded through FFmpeg and converted to the desktop's pixel format
through libswscale. Animated GIF and WebP frame delays are honored. A single
background loader fetches and decodes images so scrolling, links, resizing,
and repainting remain responsive while a page's images arrive. A bounded cache
retains up to 32 unique images, 256 frames per image, and 64 MiB of decoded
pixels per page, with repeated URLs sharing one decoded image. CSS support includes
tag/class/id and descendant/child
selectors, inline and embedded styles, multiple external stylesheets,
max-width media queries, named/hex/RGB colors, backgrounds, font size and
weight, line height, text alignment and decoration, white-space handling,
per-side margin/padding/borders, percentage and pixel width/max-width,
automatic horizontal margins, and `display: none`. Layout retains the HTML
parent tree, so container backgrounds, padding, sizing, and responsive rules
include their children instead of being painted as disconnected empty blocks.
Site-specified body margins control the page inset, while native buttons retain
centered labels unless author CSS overrides their alignment.

The default page is `https://fartshots.org`. Click the URL bar or press Ctrl+L
to enter another address. The wheel, arrow keys, Page Up/Page Down, Home, and
End scroll the document; links are clickable, and checkbox labels can reveal
hidden content.

Click a text field to focus it, type normally, use Backspace to edit, Escape to
unfocus it, or Enter to submit its enclosing GET form. The built-in
user-agent colors use the conventional white page and black text defaults;
explicit site CSS continues to override them.

The window uses the desktop resize/resize-commit protocol. Layout is recalculated
against the new viewport and redrawn into a capacity-sized surface before the
new dimensions are committed, so resizing does not permanently scale the old
frame.

The browser package depends on FFmpeg for `libavformat`, `libavcodec`,
`libavutil`, and `libswscale`. FFmpeg in turn depends on the Neutrino zlib
package used by its PNG decoder.

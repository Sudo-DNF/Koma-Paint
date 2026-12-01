# Koma Paint

Koma Paint is a free digital painting and comic studio. Its workspace is built around how illustrators work: tools and their variants on the left, layers and navigation on the right, and the canvas in the middle with nothing in the way.

![The demo illustration open in the Koma Paint workspace, with the Sub Tool panel on the left and the Overview, Layers and Color Mixing panels on the right](screenshots/demo-workspace.png)

Koma Paint is based on [Krita](https://krita.org) and keeps its painting engine, brushes, filters and file format. What changes is the workspace, the controls and a set of tools for illustration and comics. Koma Paint is not affiliated with or endorsed by the Krita Foundation.

Development used AI coding assistants; the app itself contains no generative AI features. Its only MCP support is an opt-in developer plugin for automated testing, off by default.

**Contents:** [Why make this?](#why-make-this) · [Made with Koma Paint](#made-with-koma-paint) · [The workspace](#the-workspace) · [Features](#features) · [Vector lineart](#vector-lineart) · [Comic frames and balloons](#comic-frames-and-balloons) · [Speed lines, focus lines and flashes](#speed-lines-focus-lines-and-flashes) · [Screentones](#screentones) · [Working with Krita](#working-with-krita) · [Status](#status) · [Building](#building) · [Testing and debugging with MCP](#testing-and-debugging-with-mcp) · [Licence](#licence)

## Why make this?

I love drawing in Clip Studio Paint, but there aren't any applications on Linux with similar features like vector lineart. So I'm building my own alternative with similar features, and making it open source so that not just me but everyone else can benefit from it.

Clip Studio Paint is a trademark Celsys, I am not associated with the company in any way and all rights for their software are reserved to them.

## Made with Koma Paint

A demo illustration drawn in Koma Paint, with its lineart on a vector layer:

![A bearded man in grey body armour and a brown backpack, drawn with clean black lineart against a dark sky with falling snow](screenshots/demo-artwork.png)

## The workspace

The **Koma Studio** workspace has four areas:

| Area | What it holds |
| --- | --- |
| **Tool strip** (far left) | One button per tool group: brush, figure, fill, selection, text, ruler, eyedropper, view and operation. Each button returns to the last tool you used in that group. |
| **Left panel** | The Sub Tool panel, the tool's properties, and a colour wheel. |
| **Canvas** (centre) | Your document, with nothing floating over it unless you call it up. |
| **Right panel** | The navigator, the layers and a colour mixing palette. |

Koma Paint has dark and light themes. Both use flat panels, rounded controls and the Inter and Poppins typefaces. The pink accent is kept for what matters: the active tool, the primary action and the current selection.

![The same workspace in the Koma Paint Light theme](screenshots/workspace-light.png)

## Features

### Studio Home

When no document is open, Koma Paint shows Studio Home:

- **New canvas in one click:** Illustration (A4, 300 ppi), Comic page (B5, 600 ppi, with trim guides 3 mm inside the edges), Webtoon strip (800 × 12800 px) and Animation (1920 × 1080, 24 fps). Each starts on a Paper layer with a layer to draw on above it. An animation can also open the Animation workspace. Custom size opens the full New dialog with its templates.
- **Recent files** as cards with thumbnails, folder and date, and a search box.
- **Pinned files and collections:** right-click a file to pin it or add it to a named, coloured collection. Collections are listed in the sidebar and kept between sessions.
- The canvas controls, and your Quick Access shortcut, along the bottom.

![Studio Home with the canvas presets, two recent files (one pinned and in the Harbour Tales collection), and the collections sidebar](screenshots/studio-home.png)

### Sub Tool panel

<img src="screenshots/sub-tool.png" alt="The Sub Tool panel showing the Ink group: Ink-1 Precision, Ink-2 Fineliner and Ink-3 Gpen with stroke previews" width="282" align="right">

Pick a tool on the strip, then pick a variant in the Sub Tool panel. Brush tools show their brushes in groups such as Pencil, Ink, Watercolor, Thick Paint, Gouache, Airbrush, Blend and Decoration. Each brush has a stroke preview, so you can choose by look rather than by name.

Other tools list their variants. For example, the selection tool holds rectangle, ellipse, lasso, magic wand and more.

Below the Sub Tool panel, the tool's properties show the settings that matter for that tool, such as brush smoothing or the vector eraser mode.

<br clear="right">

### Layers

<img src="screenshots/layers.png" alt="The Layers panel with Ink, Sketch (a draft layer at 45% opacity), Sea, Mountains, Sun, Sky and Paper layers" width="300" align="right">

Each row shows the layer's opacity and blending mode above its name. One-click toggles above the list:

- clip to the layer below;
- lock transparent pixels;
- lock the layer;
- draft layer;
- layer colour.

**Draft layers** show on the canvas but are left out when you export, so sketches, guides and notes stay out of the final image. In the screenshot, *Sketch* is a draft layer: its blue construction lines show under the ink but are left out of exported images.

**Paper.** New canvases start on a white Paper layer, with an empty layer above it to draw on.

All toggles go through the undo history, so they can be undone like any other change.

<br clear="right">

### Colour mixing

<img src="screenshots/color-mixing.png" alt="The Color Mixing palette with dabs of purple, pink, orange, yellow and blue paint smeared together" width="300" align="right">

A paint surface for mixing colour by hand:

- **Brush** dabs the foreground colour with a soft round brush that picks up the paint it passes over, like a wet brush.
- **Blend** smudges neighbouring colours together.
- **Pick** takes a mixed colour as the foreground colour. Ctrl+click picks in any mode.

The mixing palette is kept between sessions.

<br clear="right">

### Quick Access and the pop-up palette

Press **Shift+Q** to open your own palette of tools, brushes, colours and commands at the cursor. Items run, switch tool, select a brush or set a colour when clicked. You can add items from the current tool, brush or colour or from a searchable command list, drag them to reorder, and remove them from the context menu. The same set is also available as a panel.

![The Quick Access palette open over the canvas](screenshots/quick-access.png)

The **pop-up palette** opens under the pen or a right click. Its brush ring follows the group chosen in the Sub Tool panel, so the brushes you were just choosing from are the ones around the colour wheel.

![The pop-up palette over the canvas, with a ring of ink brushes around a colour triangle](screenshots/popup-palette.png)

### Canvas controls

| Action | Control |
| --- | --- |
| Pan | Space + drag |
| Zoom smoothly | Ctrl + Space + drag |
| Rotate | Shift + Space + drag |
| Resize the brush | Ctrl + Alt + drag |
| Quick Access | Shift + Q |

The default keyboard shortcuts follow Clip Studio Paint.

## Vector lineart

On a vector layer, a brush tool draws editable ink lines instead of pixels. Each line is rendered with the brush it was drawn with (pencil grain, textures and tapers) and keeps its pen-pressure profile, so it can be reshaped and re-rendered later.

![Lineart on a vector layer with the Correct Line Control Point tool showing a line's points](screenshots/lineart.png)

- Brush previews update only the affected image tiles while drawing. Vector-layer repaints reuse a bounded cache of brush renders, storing sparse long strokes in tiles to reduce eviction; completed strokes request a prompt layer update. These optimizations do not change the saved vector line.
- **Vector eraser.** Eraser mode has three settings, chosen in the brush tool options:
  - erase the touched area;
  - erase up to intersection: clean up overshoots where lines cross;
  - erase whole line.
- Eraser intersections are spatially indexed and the live trail avoids expensive path simplification. Its antialiased edges may differ slightly from the previous preview; erased geometry is unchanged.
- **Correct Line.** A toolbox group whose sub tools edit lines after drawing:
  - **Control Point:** drag a point to reshape a line; Shift+click a point to delete it.
  - **Adjust Line Width:** brush over lines to thicken or narrow them.
  - **Simplify Line:** smooth lines and remove extra points.
  - **Connect Lines:** drag from one line end to another to join them.

Lineart lines are saved in `.kra` files and export to SVG as ordinary filled paths.

## Comic frames and balloons

![A comic page with three framed panels divided by gutters, a speech balloon whose curved tail crosses out of the top left panel, and a rounded balloon in the bottom panel, with the Balloon tools in the Sub Tool panel](screenshots/comic-frames-balloons.png)

**Frame border folders.** A frame border folder is a layer folder whose layers only show inside its panel, with a border line around it. Draw anything in the folder and it stays inside the frame.

- **Layer → New → Add Frame Border Folder** frames the whole canvas inside a margin. You choose the border width, colour and margin.
- The **Frame Border** tool group:
  - **Rectangle Frame:** drag to add a frame. Its edges snap to the canvas, the inner border and other panels, or one gutter away from them.
  - **Polyline Frame:** click the panel's corners. Double-click, press Enter or click the first corner to finish.
  - **Frame Border Pen:** draw a panel's outline freehand.
  - **Divide Frame:** drag across panels to split them, leaving a gutter. Hold Shift for a straight cut. The tool options set the horizontal and vertical gutters and what the new panel gets: a copy of the folder and its layers, a new empty folder, or the same folder.
  - **Comic Panel Editing Tool:** Krita's knife, for cutting and joining panels.
- To reshape a frame, select its folder and use the Object tool. Move the panel, drag its points, or change its border; the layers inside stay where they are.

**Speech balloons.** The **Balloon** tool group:

- **Ellipse Balloon** and **Rounded Balloon:** drag to draw a balloon. Hold Shift for a circle or square. An ellipse balloon's outline can be smooth, a **cloud** for thoughts, or **spiky** for shouts, with a size for the bumps or points.
- **Balloon Pen:** draw a balloon's outline freehand.
- **Balloon Tail:** drag from inside a balloon to where the tail points. A speech tail can be straight or curved and is joined to the balloon's outline. A **thought** tail is a trail of shrinking bubbles.

Balloons go on a balloon layer, which is created above the current layer (above a frame folder rather than inside it, so balloons can cross panel borders). Line width, line colour and fill colour are in the tool options.

To letter a balloon, click inside it with the Text tool and type. The text is centred across and down inside the balloon, with room around it, and wraps to the balloon's shape.

### Speed lines, focus lines and flashes

![A four-panel comic page with focus lines around a lettered balloon, vertical and horizontal speed lines, and focus lines drawn in bunches, each clipped to its panel, with the Speed Lines tool's options shown](screenshots/comic-effect-lines.png)

The **Effect Lines** tool group:

- **Focus Lines:** drag from the point of interest outwards to set the clear space around it. Lines taper in from the edge towards it. Hold Shift for a circle.
- **Speed Lines:** drag in the direction of motion. Lines run parallel across the area. Hold Shift for steps of 15°.
- **Flash:** drag from the centre outwards to size a burst of spikes. Hold Shift for a round burst. The **Lines** style draws filled spikes. **Outlined burst** draws one white burst with an outline (a sea urchin flash); a gap of about 12° gives the classic star.

![A comic page with an outlined flash burst in a freehand frame, a cloud thought balloon with a trail of bubbles, and a spiky shout balloon, with the Flash tool's options shown](screenshots/comic-flash-balloons.png)

Each effect goes on its own vector layer. Inside a frame border folder the lines fill that panel and are clipped to it; otherwise they fill the canvas.

The lines stay editable. Select an effect lines layer with its tool to show handles: move or resize the clear space or the burst, or turn the speed lines. The tool options change the selected lines:

- line width, gap and length, and how much each varies;
- where speed lines sit (start, middle or end);
- drawing lines in bunches;
- colour.

**Shuffle Lines** draws them again with new variation.

### Screentones

![The demo illustration shown in screentones: the figure and the background each have a Tone effect, so their shading shows as dot screens at different frequencies](screenshots/comic-tones.png)

**Tone layers.** Select an area and choose **Layer → New → Add Tone Layer**. With nothing selected, the tone covers the canvas. You choose:

- frequency, in lines per inch;
- density;
- dot shape: round, square, diamond, ellipse or lines;
- angle;
- colour.

Paint on a tone layer with any brush to add tone, whatever the brush colour, and erase to take it away. To change the tone later, open the layer's properties.

**Tone effect.** **Layer → Tone Effect** shows any layer as dots, denser where the layer is darker, with the paper showing between them. Paint shading in greys and it prints as screentone. Untick **Show this layer as tones** to turn the effect off.

## Working with Krita

- **Files.** Documents are saved in Krita's `.kra` format and open in both applications. Draft layers are a Koma Paint addition; Krita keeps them as normal layers. In Krita, a frame border folder opens as a group with a vector transparency mask, balloons as vector shapes with text inside, speed lines, focus lines and flashes as ordinary vector layers that Krita cannot redraw from their settings, tone layers as screentone fill layers, and Tone effects as halftone filter masks.
- **Settings and resources** are shared with Krita's locations (`kritarc` and the Krita resource folder). The first time Koma Paint starts, it switches to its own theme, workspace and controls.
- **Learning.** Koma Paint uses Krita's painting engine, so most of the [Krita manual](https://docs.krita.org/en/user_manual.html) applies. That covers brushes, layers, filters, selections and animation.

## Status

Koma Paint is in active development. The workspace, Sub Tool panel, layers, colour mixing, Quick Access, vector lineart, frame border folders, speech balloons, effect lines and screentones described above are available now.

Vector lineart is arriving in steps. **Next:** pinch and redraw tools, snapping to control points, erasing across all vector layers, and converting raster lineart to vector.

## Building

Koma Paint builds the same way as Krita, with Qt 6 and KDE Frameworks 6. On Fedora:

```bash
sudo dnf builddep krita
sudo dnf install extra-cmake-modules ccache
```

Koma Paint also needs the header-only libraries [Immer](https://github.com/arximboldi/immer), [Zug](https://github.com/arximboldi/zug) and [Lager](https://github.com/arximboldi/lager). Install them to a local prefix and pass that prefix as `CMAKE_PREFIX_PATH`. Then configure and build:

```bash
cmake -S . -B ../build -G Ninja \
    -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_INSTALL_PREFIX="$PWD/../install" \
    -DCMAKE_PREFIX_PATH=/path/to/deps/prefix \
    -DBUILD_WITH_QT6=ON -DALLOW_UNSTABLE=QT6 \
    -DBUILD_TESTING=OFF
ninja -C ../build install
```

To run Koma Paint from the install prefix, point the library and data paths at it:

```bash
PREFIX="$PWD/../install"
LD_LIBRARY_PATH="$PREFIX/lib64" \
XDG_DATA_DIRS="$PREFIX/share:/usr/local/share:/usr/share" \
KRITA_PLUGIN_PATH="$PREFIX/lib64/kritaplugins" \
"$PREFIX/bin/komapaint"
```

For everything else about building, see the [Krita build documentation](https://docs.krita.org/en/untranslatable_pages/building_krita.html). It applies to Koma Paint as well.

## Testing and debugging with MCP

Koma Paint ships an [MCP](https://modelcontextprotocol.io) server for automated testing and debugging. An MCP client such as Claude Code can:

- launch Koma Paint in a throwaway profile, with or without a window, or attach to a running session;
- paint with the real tools, using mouse or pen input that goes through the canvas input handling;
- open documents, edit layers and choose brushes;
- operate panels, menus and dialogs;
- take screenshots, check pixels and read the console output.

The screenshots in this README were taken with it. The repository's `.mcp.json` registers it for Claude Code. See [dev-tools/komapaint-mcp](dev-tools/komapaint-mcp/README.md) for the tools and how to connect.

## Licence

Koma Paint is free software, released under the GNU General Public License, version 3 or later, like Krita. Individual files carry their own SPDX headers, and the licence texts are in [LICENSES](LICENSES) and [COPYING](COPYING). Bundled fonts (Inter and Poppins) are under the SIL Open Font License; see `krita/data/uifonts`.

## Credits

Koma Paint stands on the work of the Krita developers and the KDE community. The full list of Krita contributors is in Help > About Koma Paint. Krita lives at [krita.org](https://krita.org) and [invent.kde.org/graphics/krita](https://invent.kde.org/graphics/krita).

If you are a Krita developer and you are seeing this message, I want to give a huge applause to you guys for doing the amazing work you are doing on Krita, ive been using it since I started making digital art in 2016 and its been a great software.

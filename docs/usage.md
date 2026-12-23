# User guide

[← README](../README.md) · [Installation](installation.md) · [Slideshow](slideshow.md) ·
[Monitor alignment](monitors.md) · [Command line](command-line.md)

## Open, adjust, and apply

1. Click **Open** to select an image, drop one into the window, or choose
   **Open → Paste image** (**Ctrl+V**) to use an image from the clipboard.
2. Adjust the image and monitor overlay using the controls below.
3. Open **Apply** to save your current crops as a library set.
   - **Apply to Desktop** uses the set on the current Plasma activity.
   - **Apply to Lock Screen** spans the set across your displays the next time you lock the session.
   - **Save to Library** saves the set without changing your wallpaper and keeps the editor open.
4. Click **Export** to save crop files in a folder you choose.

| Action | Control |
| --- | --- |
| Resize or stretch the image | Drag an image corner handle |
| Keep the image’s proportions while resizing | Hold **Shift** while dragging a handle |
| Move the monitor overlay | Drag it with the left mouse button |
| Resize the monitor overlay | Drag it with the right mouse button |
| Zoom the editor | **Ctrl + mouse wheel** |
| Pan the zoomed view | Drag with the middle mouse button |

Diagonal resizing of the monitor overlay has a known issue; use horizontal or
vertical dragging instead.

### Copy from a browser

Open the full-size wallpaper in your browser and choose **Copy Image**. In the
editor, press **Ctrl+V**. This works with online browsing disabled. Copying a
link or a page address won't download the file. Copying a thumbnail gives you
only the thumbnail's pixels.

Pasted images can be up to 64 megapixels. The app keeps the image in memory
until you save a set or apply it. At that point it saves a PNG in the
[originals folder](#files-and-preferences) so you can adjust the framing later.

## Fit the image

Click the translucent stretch icon in the preview’s upper-right corner
(**Stretch across screens**) to stretch the entire original image across the
combined monitor layout, filling its width and height. This changes the image’s
proportions when its aspect ratio differs from the layout. Monitor positions and
physical bezel gaps are preserved; image content in gaps or outside the panels of
an uneven arrangement remains hidden. You can still adjust the image and layout
afterward. Click the active icon again to restore the original image and the
monitor layout shown when it was first loaded.

The adjacent outward-arrow icon, **Fill panorama**, scales one continuous image
proportionally to fill the complete monitor arrangement. Excess content is cropped
symmetrically at the top/bottom or sides; the image is never repeated or stretched.
Monitor positions and physical bezel gaps stay intact. Both actions start from the
original image. The active icon stays highlighted; click it again to return to
the initially loaded view, or click the other icon to switch modes. Loading a
new image clears the active mode.

## Split a folder

Choose <kbd>Open → Split folder…</kbd> to process every supported image directly
inside a folder. Select **Export** or **Library (save without applying)**, then
choose centered largest fit, stretch, or panorama for each image. Physical monitor
settings, image format, JPEG quality, and the export filename template are reused.

The batch destination, layout, collision choice, and folders are remembered as
defaults for the next batch, including after restarting the app. Each image is
fitted automatically; manual crop positioning from the editor is not copied.

Subfolders are excluded. Export to a different folder to keep source images safe.
Batch exports default to creating revisions, and offer replace or skip on collisions.
Cancel stops before the next image and keeps completed output; the final summary
lists failures and skipped images.

## Try it on the desktop

Click <kbd>Preview</kbd> to temporarily apply the current crop to the desktop.
The app minimizes while a countdown and **End Preview** button are shown.
The previous wallpaper returns after **15 seconds** by default, when you end the
preview, or when you close the preview dialog. Change **Preview duration** in
<kbd>Settings → General</kbd> (1–300 seconds).

For an unobstructed view, enable **Hide all windows during preview** next to
the duration. Both the editor and online gallery then use Plasma’s **Show
Desktop** mode. Windows return when the timer expires. Leave Show Desktop
to end the preview early. If Show Desktop is unavailable, the usual countdown
dialog appears.

Preview uses temporary crops and
does not add a set to the library or write to your export folder. Temporary files
are removed after Plasma confirms restoration; if restoration fails, the dialog
keeps them and offers another attempt. Desktop slideshow rotation pauses during
a preview. Other activities' wallpapers are left as they were.

## Export settings

Open **Settings → General** to configure:

| Setting | Behavior |
| --- | --- |
| Input and export folders | Remember the folders used to open images and save crops |
| Filename template | Supports `{source}`, `{screen}`, `{number}`, `{revision}`, and `{digest}` |
| Image format and JPEG quality | Choose automatic, PNG, or JPEG output and its quality |
| Existing exports | Ask, replace files, or create a revision |

Automatic format keeps PNG sources lossless, uses high-quality JPEG for other
opaque sources, and always uses PNG when transparency is present. The source image
is never modified.

Uncheck **Close after applying wallpaper** to keep
the window open after applying a desktop or lock screen wallpaper from the editor.
Closing after applying is enabled by default.

## Library folder

Set **Library folder** in <kbd>Settings → General</kbd> to choose a different
location for managed sets. The Apply menu, the Library, batch saves, and
slideshow rotation all use that location. Existing sets stay in their original
folder. Switch back to access them. If you switch to another library, choose its
sets in the slideshow playlist before resuming rotation. **Restore Defaults**
returns to the standard library folder and resets the remembered batch choices
and preview duration.

## Saved wallpaper sets

Use <kbd>Library</kbd> to browse saved sets. Click **Name** or **Date Added** to
sort the list. Drag the divider beside the list to resize the thumbnails, or
drag the divider below the preview to give the image or its details more room.
Select a set to see its preview, source image path,
creation time, monitor layout, crop mappings, and generated file paths. Reapply
uses the saved crops when the desktop display arrangement and resolutions match.
Export saves a set's existing crops using
the configured export folder, filename template, and collision handling, without
reopening or recropping the source. Renaming changes the library label.

A warning icon marks sets whose saved crops differ from your current monitor
layout or calibration. To update them together, choose **All sets**, leave the
checkboxes clear, and click **Re-crop Outdated Sets**. You can also filter
by collection. To update specific sets, check them and choose **Batch Actions
→ Re-crop for Current Monitors**. The count includes only outdated sets.

Confirm once to replace the crops in place. Sets that used the full image
stretch to the new layout. Full panoramas are rendered again from the original
at the new aspect ratio. Custom crops keep their saved framing.
Canceling keeps completed updates. If an original is missing
or the saved framing cannot be verified, the set stays unchanged. Open the
details in the results dialog to see which sets need attention.

To change the framing of several sets at once, check them and open **Batch
Actions**. Both options below replace the framing of every checked set,
including up-to-date sets, and preserve monitor offsets and gaps.

- **Stretch Across Screens** fits the entire original image to the outer edges
  of the layout. This can change the image's proportions. Use it if an earlier
  update left unwanted strips outside the monitor outlines.
- **Fill Panorama** keeps the original proportions, centers the image, and
  trims excess content from the sides or the top and bottom.

To edit a set, select it and click **Re-crop Original** above the preview.
This opens the original image directly in the editor with your saved framing,
even if your monitors haven't changed. If the image was moved, locate it when
prompted. The editor fits your current monitors into the previous framing.
Choose **Replace Library Set** to update the original set in place. It keeps its
name and its place in any slideshow playlist. The new crops are used the next
time the set is applied or played. To keep a separate version, choose
**Apply → Save to Library**. Older sets may need a framing check if the
original rendering cannot be recovered.
Re-cropping needs the original image because the saved crops only contain the
areas that were visible before.

Replacing or batch re-cropping a set automatically removes unused old crops
after the new ones are saved. If Plasma still references an old file or its
usage cannot be checked, PlasmaSpan leaves it in place and tries again when
you replace or reapply that set, including on the lock screen.

To span the Plasma lock screen, select a set and click **Set as Lock Screen**.
The set must match your current display layout. The app installs its bundled
wallpaper plugin for your account on first use. The next time you lock the
session, each display shows its matching crop. You can switch wallpaper types
in Plasma's **Screen Locking → Configure Appearance** settings.

Deletion removes only managed files and is blocked while Plasma references a set
on any activity or on the lock screen, or when those references cannot be checked.
Replace the wallpaper wherever the set is used before deleting. Exports and source
images are kept.

To rotate saved sets automatically, see the [slideshow guide](slideshow.md). For
different pixel densities, height offsets, or bezel gaps, see
[physical monitor alignment](monitors.md).

## Collections

A set contains the crops for one wallpaper. A collection groups sets by theme.
For example, a sunset can belong to both **Coastlines** and **Favorites** with
one copy of its crops.

1. In **Library**, highlight a set or check several. Choose **Add to collection →
   New collection…** and enter a name. To add more, choose **All sets**, check
   the wallpapers, and pick the name under **Add to collection**.
2. Choose a collection in the filter to see its members. **Select all** acts on
   the visible sets. **Remove from collection** keeps the sets in your library.
3. Use **Manage collections** to create an empty collection or rename or delete
   the current one. Deleting a collection keeps all sets and saved playlists.
   **Delete selected** deletes the actual sets from the library and every collection.

Membership is saved in `collections.json` in the current library folder. Renaming
a set or replacing its crops keeps its memberships. To rotate a theme, use
**Change collection** and **Select all** in the [slideshow dialog](slideshow.md).

## Browse online wallpapers

Turn on **Enable online wallpaper browsing** under **Settings → General**,
then choose **Open → Browse online wallpapers…**. This feature is off by
default. Choose a **Service**, enter keywords if you like, and press **Search**
or Enter. The browser remembers your last service and requests results and
thumbnails from it when you reopen the window. Keywords are cleared when
you switch services or close the browser.

- **Wallhaven** works without a key. Choose **General**, **Anime**, **People**,
  or a combination. **SFW only** is the default. Wallhaven’s **Sketchy** rating
  may include suggestive images. **Automatic** shows the latest uploads or
  sorts keyword searches by relevance. Choose **Toplist** for a time period.
  Filter by color, aspect ratio, and minimum or exact resolution. Try
  **Dual (32:9)** and **At least** **3840 × 1080** for two Full HD displays.
- **PanoWall** offers photographs for one to four horizontal screens.
  **Automatic** uses your screen count and suggests a download resolution.
  Override either setting for a different crop. Search by photo title or
  filter by season and time of day. No key is needed.
- **Perfect Hue** requires a free API key. Click **Get a free key**, sign in
  on the site, then paste the key into **API key** and press Enter. The key
  stays in memory until you close the browser and is sent only to Perfect Hue’s
  catalog API. Search titles or filenames, choose a screen format, or sort by
  date, hue, likes, or downloads.
- **Wikimedia Commons** opens with **Quality panoramas**. For a wider search,
  choose **Panoramas category** or **All images**. A blank search under
  **All images** starts with landscapes. Choose a minimum resolution, file
  type, and sort order. No key is needed. Check **View source** for the
  author and license of each file.

Content ratings apply only to Wallhaven. Each service remembers its own filters
and presets. Filter changes refresh the current search. Choose **Presets →
Save filters as…** to name a combination. Select a preset to reuse it with the
current keywords. Saving under an existing name asks before replacing it.
**Presets → Delete preset** removes a saved combination. **Reset filters** keeps
your presets and search terms.

Leave **Columns** on **Auto** to fit the results to the window. Choose **1**
or **2** for a closer look at panoramas, or use up to **6** columns for a
denser grid. Scroll to see the rest of the page. Changing the column count
keeps your selection and the same search results. The browser remembers your
choice across services and sessions.

Select a thumbnail to see the available actions.

- **View source** opens the wallpaper page in your browser. Check the creator’s
  terms before sharing or reusing an image.
- **Preview** temporarily applies the selected wallpaper to your desktop using
  **Library layout**. This also works for pasted images. The [preview timer](#try-it-on-the-desktop)
  restores your previous wallpaper, or click **End Preview** to return sooner.
  Previewing does not save an original or add a library set.
- **Save to Library** creates a set for your current monitors without changing
  the desktop. **Library layout** controls how downloads and pasted images are
  framed. **Fill panorama** (the default) fills the layout proportionally.
  **Centered largest fit** takes the largest centered crop at the original
  resolution. **Stretch across screens** fits the whole image and may change its
  proportions. The browser remembers this choice separately from **Split folder**.
  Choose a collection or click **New…** before saving to add the set to a theme.
- **Open in Editor** downloads the image for manual framing. Save it with
  **Apply → Save to Library**, then assign collections in the Library.

**Save to Library** and **Open in Editor** keep the original JPEG or PNG (up to 64 MiB and 64
megapixels) in the [originals folder](#files-and-preferences) for re-cropping.
Deleting a set keeps that original. Disabling online browsing leaves saved images and sets
available offline. Slideshows use local crops and never fetch new images.

After you [copy a full-size image from a browser](#copy-from-a-browser),
press **Ctrl+V** in the gallery. The selected **Clipboard** preview is local. You
can open it in the editor or save it directly to a collection. Pasting again
replaces this preview. Changing pages, filters, or searches clears it.

## Files and preferences

Preferences follow the XDG base-directory convention and are stored in
`~/.config/plasmaspan/settings.conf`. Managed wallpaper sets created by the
**Apply** menu or a library batch are stored in
`~/.local/share/plasmaspan/sets` by default, or in your configured library folder.

Use **Settings → General → Downloads and pasted images** to choose where new downloads
and pasted images are saved. Select a folder with **Browse** or enter its full
path. Clear the field to use the `originals` subfolder of the current library.
Changing this setting leaves existing originals and their saved paths in place.
Library crops and exports still use their own folders.

Exports belong to you. Applied crops and their JSON manifest are kept in the
library so Plasma can keep referencing them after the app closes. Applying a set
uses [Plasma’s D-Bus scripting API](https://develop.kde.org/docs/plasma/scripting/api/).

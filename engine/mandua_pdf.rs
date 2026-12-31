//! What Mandu'a adds to the library of the diagram engine: measuring text and writing PDF
//! files, with the parts that the engine has for its own. Where things go is decided by the
//! caller, `core/src/pdf.cc`. All sizes are in points, from the top left corner.
//!
//! The interface for C is in `mandua_pdf.h`.

use std::collections::{BTreeSet, HashMap};
use std::num::NonZeroU16;
use std::ops::Range;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::sync::Arc;

use harfrust::{Buffer, Direction, Feature, ShapeOptions, ShaperFont, Tag as FontTag};
use krilla::action::{Action, LinkAction};
use krilla::annotation::{Annotation, LinkAnnotation, Target};
use krilla::color::rgb;
use krilla::destination::XyzDestination;
use krilla::geom::{Path, PathBuilder, Point, Rect, Size, Transform};
use krilla::image::Image;
use krilla::metadata::Metadata;
use krilla::outline::{Outline, OutlineNode};
use krilla::page::PageSettings;
use krilla::paint::{Fill, LineCap, LineJoin, Stroke};
use krilla::surface::Surface;
use krilla::tagging::{
    Artifact, ArtifactType, ContentTag, Identifier, ListNumbering, Node, SpanTag,
    TableHeaderScope, Tag, TagGroup, TagKind, TagTree,
};
use krilla::text::{Font, GlyphId, KrillaGlyph};
use krilla::{Data, Document};
use krilla_svg::{SurfaceExt, SvgSettings};
use serde_json::Value;
use skrifa::{FontRef, MetadataProvider};
use unicode_segmentation::UnicodeSegmentation;
use usvg::fontdb;

const BOLD: u32 = 1;
const ITALIC: u32 = 2;
const CODE: u32 = 4;
/// Drawings are read by functions that call themselves.
const STACK: usize = 64 << 20;

type Problem = String;

/// A face that can be measured and embedded.
struct Face {
    font: Font,
    shaper: harfrust::Font,
}

pub struct ManduaPdf {
    fonts: Arc<fontdb::Database>,
    /// Faces for each style, chosen at the beginning.
    styles: [fontdb::ID; 8],
    /// Whether the fonts of the system were read, which takes long and is seldom needed.
    all: bool,
    faces: HashMap<fontdb::ID, Option<Arc<Face>>>,
    /// Which face has some letters that the usual one lacks.
    others: HashMap<(u32, String), Option<fontdb::ID>>,
    /// Letters that no font has, since they were last asked for.
    missing: BTreeSet<String>,
}

/// Letters of one face, in the order in which they are drawn.
struct Run {
    face: Arc<Face>,
    glyphs: Vec<KrillaGlyph>,
    range: Range<usize>,
}

impl Run {
    fn advance(&self) -> f32 {
        self.glyphs.iter().map(|glyph| glyph.x_advance).sum()
    }
}

fn read_system_fonts(fonts: &mut fontdb::Database) {
    if cfg!(target_os = "android") {
        fonts.load_fonts_dir("/system/fonts");
    } else {
        fonts.load_system_fonts();
    }
}

fn query(fonts: &fontdb::Database, family: &str, style: u32) -> Option<fontdb::ID> {
    fonts.query(&fontdb::Query {
        families: &[fontdb::Family::Name(family)],
        weight: if style & BOLD != 0 { fontdb::Weight::BOLD } else { fontdb::Weight::NORMAL },
        stretch: fontdb::Stretch::Normal,
        style: if style & ITALIC != 0 { fontdb::Style::Italic } else { fontdb::Style::Normal },
    })
}

/// What only changes how others look, so that no font needs to have it.
fn is_invisible(letter: char) -> bool {
    letter.is_control()
        || matches!(letter, '\u{200b}'..='\u{200f}' | '\u{2028}'..='\u{202e}' | '\u{2060}'..='\u{206f}')
        || matches!(letter, '\u{fe00}'..='\u{fe0f}' | '\u{feff}' | '\u{ad}' | '\u{e0000}'..='\u{e0fff}')
}

fn is_emoji(letters: &str) -> bool {
    letters.contains('\u{fe0f}')
        || letters.chars().any(|letter| matches!(letter, '\u{1f000}'..='\u{1faff}'))
}

fn has_all(fonts: &fontdb::Database, id: fontdb::ID, letters: &str) -> bool {
    fonts
        .with_face_data(id, |data, index| {
            FontRef::from_index(data, index).is_ok_and(|font| {
                let map = font.charmap();
                letters.chars().all(|letter| is_invisible(letter) || map.map(letter).is_some())
            })
        })
        .unwrap_or(false)
}

impl ManduaPdf {
    fn new(files: Vec<Vec<u8>>, text: &str, code: &str) -> Result<Self, Problem> {
        let mut fonts = fontdb::Database::new();
        for file in files {
            fonts.load_font_data(file);
        }
        let ours: Vec<(String, bool)> = fonts
            .faces()
            .filter_map(|face| face.families.first().map(|name| (name.0.clone(), face.monospaced)))
            .collect();
        let own = |fixed: bool| {
            ours.iter().find(|(_, one)| *one == fixed).map(|(name, _)| name.clone()).unwrap_or_default()
        };
        let mut all = false;
        if !text.is_empty() || !code.is_empty() || ours.is_empty() {
            read_system_fonts(&mut fonts);
            all = true;
        }
        let names = [
            if text.is_empty() { own(false) } else { text.to_owned() },
            if code.is_empty() { own(true) } else { code.to_owned() },
        ];
        fonts.set_sans_serif_family(&names[0]);
        fonts.set_serif_family(&names[0]);
        fonts.set_monospace_family(&names[1]);
        let mut styles = [fontdb::ID::dummy(); 8];
        for (style, id) in (0u32..).zip(styles.iter_mut()) {
            let name = &names[usize::from(style & CODE != 0)];
            *id = query(&fonts, name, style).ok_or_else(|| name.clone())?;
        }
        Ok(Self { fonts: Arc::new(fonts), styles, all, faces: HashMap::new(), others: HashMap::new(), missing: BTreeSet::new() })
    }

    fn read_all(&mut self) {
        if !self.all {
            read_system_fonts(Arc::make_mut(&mut self.fonts));
            self.all = true;
        }
    }

    fn face(&mut self, id: fontdb::ID) -> Option<Arc<Face>> {
        let fonts = &self.fonts;
        self.faces
            .entry(id)
            .or_insert_with(|| {
                let (data, index) = fonts.with_face_data(id, |data, index| {
                    (Arc::new(data.to_vec()) as Arc<dyn AsRef<[u8]> + Send + Sync>, index)
                })?;
                Some(Arc::new(Face {
                    font: Font::new(Data::from(data.clone()), index)?,
                    shaper: harfrust::Font::new(data, index)?,
                }))
            })
            .clone()
    }

    /// Finds a face for the letters of one character as people see it.
    fn face_for(&mut self, style: u32, letters: &str) -> fontdb::ID {
        let usual = self.styles[style as usize & 7];
        if letters.is_ascii() || (!is_emoji(letters) && has_all(&self.fonts, usual, letters)) {
            return usual;
        }
        let key = (style, letters.to_owned());
        if let Some(known) = self.others.get(&key) {
            if known.is_none() {
                self.missing.insert(key.1);
            }
            return known.unwrap_or(usual);
        }
        self.read_all();
        let emoji = is_emoji(letters);
        let mut best = (i32::MIN, None);
        for face in self.fonts.faces() {
            let name = face.families.first().map_or("", |name| name.0.as_str());
            let mut score = 0;
            if name.contains("Emoji") == emoji {
                score += 100;
            }
            if name.starts_with("Noto Sans") || name.starts_with("Roboto") || name == "DejaVu Sans" {
                score += 20;
            }
            if (face.weight >= fontdb::Weight::SEMIBOLD) == (style & BOLD != 0) {
                score += 8;
            }
            if (face.style != fontdb::Style::Normal) == (style & ITALIC != 0) {
                score += 4;
            }
            if face.monospaced == (style & CODE != 0) {
                score += 2;
            }
            if score > best.0 && has_all(&self.fonts, face.id, letters) {
                best = (score, Some(face.id));
            }
        }
        if best.1.is_none() {
            self.missing.insert(key.1.clone());
        }
        self.others.insert(key, best.1);
        best.1.unwrap_or(usual)
    }

    /// Turns a line into letters of the fonts, from left to right as they are seen.
    fn shape(&mut self, style: u32, text: &str) -> Vec<Run> {
        let mut runs = Vec::new();
        let bidi = unicode_bidi::BidiInfo::new(text, None);
        for paragraph in &bidi.paragraphs {
            let (levels, ranges) = bidi.visual_runs(paragraph, paragraph.range.clone());
            for range in ranges {
                let backwards = levels[range.start].is_rtl();
                let mut parts: Vec<(fontdb::ID, Range<usize>)> = Vec::new();
                for (at, letters) in text[range.clone()].grapheme_indices(true) {
                    let start = range.start + at;
                    let end = start + letters.len();
                    let id = self.face_for(style, letters);
                    match parts.last_mut() {
                        Some((last, part)) if *last == id => part.end = end,
                        _ => parts.push((id, start..end)),
                    }
                }
                if backwards {
                    parts.reverse();
                }
                for (id, part) in parts {
                    if let Some(face) = self.face(id) {
                        let glyphs = shape_part(&face, &text[part.clone()], part.start, backwards, style);
                        runs.push(Run { face, glyphs, range: part });
                    }
                }
            }
        }
        runs
    }

    fn measure(&mut self, style: u32, text: &str) -> f32 {
        self.shape(style, text).iter().map(Run::advance).sum()
    }

    fn drawing(&mut self, svg: &str) -> Result<usvg::Tree, Problem> {
        let usual = self.styles[0];
        let foreign: String = svg.chars().filter(|letter| !letter.is_ascii()).collect();
        if !has_all(&self.fonts, usual, &foreign) {
            self.read_all();
        }
        let family = self
            .fonts
            .face(usual)
            .and_then(|face| face.families.first().map(|name| name.0.clone()))
            .unwrap_or_default();
        let options =
            usvg::Options { fontdb: self.fonts.clone(), font_family: family, ..Default::default() };
        usvg::Tree::from_str(svg, &options).map_err(|error| error.to_string())
    }
}

fn shape_part(face: &Face, text: &str, offset: usize, backwards: bool, style: u32) -> Vec<KrillaGlyph> {
    let mut buffer = Buffer::new();
    buffer.push_str(text);
    buffer.guess_segment_properties();
    buffer.set_direction(if backwards { Direction::RightToLeft } else { Direction::LeftToRight });
    // Code is shown letter by letter.
    let apart = [
        Feature::new(FontTag::new(b"calt"), 0, ..),
        Feature::new(FontTag::new(b"liga"), 0, ..),
    ];
    let mut options = ShapeOptions::new();
    if style & CODE != 0 {
        options = options.features(&apart);
    }
    if harfrust::shape(&ShaperFont::new(&face.shaper), &mut buffer, options).is_err() {
        return Vec::new();
    }
    let infos = buffer.glyph_infos();
    let positions = buffer.glyph_positions();
    let mut starts: Vec<usize> = infos.iter().map(|info| info.cluster as usize).collect();
    starts.sort_unstable();
    starts.dedup();
    let em = face.font.units_per_em();
    infos
        .iter()
        .zip(positions)
        .map(|(info, position)| {
            let start = info.cluster as usize;
            let next = starts.partition_point(|one| *one <= start);
            let end = starts.get(next).copied().unwrap_or(text.len());
            KrillaGlyph::new(
                GlyphId::new(info.glyph_id),
                position.x_advance as f32 / em,
                position.x_offset as f32 / em,
                position.y_offset as f32 / em,
                position.y_advance as f32 / em,
                offset + start..offset + end,
                None,
            )
        })
        .collect()
}

fn number(value: &Value) -> Result<f32, Problem> {
    value.as_f64().map(|number| number as f32).filter(|number| number.is_finite()).ok_or_else(|| "not a number".into())
}

fn text<'a>(value: &'a Value, name: &str) -> &'a str {
    value.get(name).and_then(Value::as_str).unwrap_or_default()
}

fn list<'a>(value: &'a Value, name: &str) -> &'a [Value] {
    value.get(name).and_then(Value::as_array).map_or(&[], Vec::as_slice)
}

fn rectangle(value: &Value) -> Result<Rect, Problem> {
    Rect::from_xywh(number(&value[0])?, number(&value[1])?, number(&value[2])?, number(&value[3])?)
        .ok_or_else(|| "not a rectangle".into())
}

fn colour(value: &Value) -> Result<rgb::Color, Problem> {
    let name = value.as_str().unwrap_or_default();
    let parsed = name.strip_prefix('#').filter(|digits| digits.len() == 6);
    let parsed = parsed.and_then(|digits| u32::from_str_radix(digits, 16).ok());
    let [_, red, green, blue] = parsed.ok_or_else(|| format!("not a colour: {name}"))?.to_be_bytes();
    Ok(rgb::Color::new(red, green, blue))
}

fn rounded(rect: Rect, radius: f32) -> Option<Path> {
    let mut path = PathBuilder::new();
    let radius = radius.min(rect.width() / 2.0).min(rect.height() / 2.0);
    if radius <= 0.0 {
        path.push_rect(rect);
        return path.finish();
    }
    let (left, top, right, bottom) = (rect.left(), rect.top(), rect.right(), rect.bottom());
    path.move_to(left + radius, top);
    path.line_to(right - radius, top);
    path.quad_to(right, top, right, top + radius);
    path.line_to(right, bottom - radius);
    path.quad_to(right, bottom, right - radius, bottom);
    path.line_to(left + radius, bottom);
    path.quad_to(left, bottom, left, bottom - radius);
    path.line_to(left, top + radius);
    path.quad_to(left, top, left + radius, top);
    path.close();
    path.finish()
}

fn image(file: &[u8]) -> Result<Image, Problem> {
    let data = Data::from(file.to_vec());
    match file {
        [0x89, b'P', b'N', b'G', ..] => Image::from_png(data, true),
        [0xff, 0xd8, ..] => Image::from_jpeg(data, true),
        [b'G', b'I', b'F', ..] => Image::from_gif(data, true),
        [b'R', b'I', b'F', b'F', _, _, _, _, b'W', b'E', b'B', b'P', ..] => Image::from_webp(data, true),
        _ => Err("unknown picture".into()),
    }
}

/// Paints, one after another, with either the inside or the outline of shapes.
struct Page<'a, 'b> {
    surface: Surface<'a>,
    /// The part of the text that is being drawn, if any.
    open: Option<Option<u64>>,
    parts: &'b mut HashMap<u64, Vec<Identifier>>,
}

impl Page<'_, '_> {
    /// Tells readers which part of the document comes next, or that it is decoration.
    fn belong(&mut self, part: Option<u64>) {
        if self.open == Some(part) {
            return;
        }
        self.close();
        let id = self.surface.start_tagged(match part {
            Some(_) => ContentTag::Span(SpanTag::empty()),
            None => ContentTag::Artifact(Artifact::with_kind(ArtifactType::Other)),
        });
        if let Some(part) = part {
            self.parts.entry(part).or_default().push(id);
        }
        self.open = Some(part);
    }

    fn close(&mut self) {
        if self.open.take().is_some() {
            self.surface.end_tagged();
        }
    }

    fn fill(&mut self, item: &Value) -> Result<(), Problem> {
        let paint = colour(&item["colour"])?;
        self.surface.set_stroke(None);
        self.surface.set_fill(Some(Fill { paint: paint.into(), ..Default::default() }));
        Ok(())
    }

    fn outline(&mut self, item: &Value) -> Result<(), Problem> {
        self.surface.set_fill(None);
        self.surface.set_stroke(Some(Stroke {
            paint: colour(&item["colour"])?.into(),
            width: number(&item["line"])?,
            line_cap: LineCap::Round,
            line_join: LineJoin::Round,
            ..Default::default()
        }));
        Ok(())
    }

    fn draw(&mut self, pdf: &mut ManduaPdf, item: &Value, files: &[&[u8]]) -> Result<(), Problem> {
        let kind = text(item, "kind");
        if kind == "link" {
            return Ok(());
        }
        self.belong(item.get("part").and_then(Value::as_u64));
        match kind {
            "text" => {
                self.fill(item)?;
                let words = text(item, "text");
                let size = number(&item["size"])?;
                let style = item["style"].as_u64().unwrap_or(0) as u32;
                let mut at = Point::from_xy(number(&item["x"])?, number(&item["y"])?);
                for run in pdf.shape(style, words) {
                    // Its letters say where they are in the words of the run.
                    let glyphs: Vec<_> = run
                        .glyphs
                        .iter()
                        .cloned()
                        .map(|mut glyph| {
                            glyph.text_range = glyph.text_range.start - run.range.start
                                ..glyph.text_range.end - run.range.start;
                            glyph
                        })
                        .collect();
                    let part = &words[run.range.clone()];
                    self.surface.draw_glyphs(at, &glyphs, run.face.font.clone(), part, size, false);
                    at = Point::from_xy(at.x + run.advance() * size, at.y);
                }
            }
            "box" => {
                if item.get("line").is_some() {
                    self.outline(item)?;
                } else {
                    self.fill(item)?;
                }
                let radius = item.get("radius").map_or(Ok(0.0), number)?;
                if let Some(path) = rounded(rectangle(&item["at"])?, radius) {
                    self.surface.draw_path(&path);
                }
            }
            "stroke" => {
                self.outline(item)?;
                let mut path = PathBuilder::new();
                for (i, point) in list(item, "points").iter().enumerate() {
                    let (x, y) = (number(&point[0])?, number(&point[1])?);
                    if i == 0 { path.move_to(x, y) } else { path.line_to(x, y) }
                }
                if let Some(path) = path.finish() {
                    self.surface.draw_path(&path);
                }
            }
            "picture" | "drawing" => {
                let at = rectangle(&item["at"])?;
                let file = item["file"].as_u64().and_then(|file| files.get(file as usize));
                let file = file.ok_or("no such file")?;
                let size = Size::from_wh(at.width(), at.height()).ok_or("no size")?;
                self.surface.push_transform(&Transform::from_translate(at.left(), at.top()));
                let drawn = if kind == "picture" {
                    image(file).map(|image| self.surface.draw_image(image, size))
                } else {
                    let svg = std::str::from_utf8(file).map_err(|error| error.to_string());
                    svg.and_then(|svg| pdf.drawing(svg)).map(|tree| {
                        self.surface.draw_svg(&tree, size, SvgSettings::default());
                    })
                };
                self.surface.pop();
                drawn?;
            }
            other => return Err(format!("unknown: {other}")),
        }
        Ok(())
    }
}

fn group(value: &Value) -> Result<TagGroup, Problem> {
    let name = text(value, "kind");
    let alt = Some(text(value, "alt").to_owned()).filter(|alt| !alt.is_empty());
    let label_alt = alt.clone();
    let mut kind: TagKind = match name {
        "paragraph" => Tag::P.into(),
        "quote" => Tag::BlockQuote.into(),
        "code" => Tag::Code.into(),
        "list" => Tag::L(ListNumbering::Disc).into(),
        "numbers" => Tag::L(ListNumbering::Decimal).into(),
        "item" => Tag::LI.into(),
        "label" => Tag::Lbl.into(),
        "body" => Tag::LBody.into(),
        "table" => Tag::Table.into(),
        "row" => Tag::TR.into(),
        "header" => Tag::TH(TableHeaderScope::Column).into(),
        "cell" => Tag::TD.into(),
        "figure" => Tag::Figure(alt).into(),
        "link" => Tag::Link.into(),
        "contents" => Tag::TOC.into(),
        "entry" => Tag::TOCI.into(),
        _ => {
            let level = name.strip_prefix("heading").and_then(|level| level.parse().ok());
            let level = level.and_then(NonZeroU16::new).ok_or_else(|| format!("unknown: {name}"))?;
            Tag::Hn(level, alt).into()
        }
    };
    // The label of an item says whether its task is done, for whoever
    // reads the file aloud; what is drawn is only a box.
    if name == "label" {
        kind.as_any_mut().set_actual_text(label_alt);
    }
    Ok(TagGroup::new(kind))
}

/// Adds the parts of an element, and says whether it has any.
fn structure(
    value: &Value,
    parts: &mut HashMap<u64, Vec<Identifier>>,
) -> Result<Option<Node>, Problem> {
    let mut group = group(value)?;
    let mut any = false;
    for one in list(value, "has") {
        if let Some(part) = one.as_u64() {
            for id in parts.remove(&part).unwrap_or_default() {
                group.push(id);
                any = true;
            }
        } else if let Some(node) = structure(one, parts)? {
            group.push(node);
            any = true;
        }
    }
    Ok(any.then(|| Node::Group(group)))
}

fn outline(headings: &[Value]) -> Result<Outline, Problem> {
    // The ones that are open, with their level.
    let mut open: Vec<(u64, OutlineNode)> = Vec::new();
    let mut outline = Outline::new();
    let mut close = |open: &mut Vec<(u64, OutlineNode)>, level: u64| {
        while open.last().is_some_and(|(last, _)| *last >= level) {
            if let Some((_, node)) = open.pop() {
                match open.last_mut() {
                    Some((_, parent)) => parent.push_child(node),
                    None => outline.push_child(node),
                }
            }
        }
    };
    for heading in headings {
        let level = heading["level"].as_u64().unwrap_or(1);
        close(&mut open, level);
        let page = heading["page"].as_u64().unwrap_or(0) as usize;
        let place = XyzDestination::new(page, Point::from_xy(0.0, number(&heading["y"])?));
        open.push((level, OutlineNode::new(text(heading, "text").to_owned(), place)));
    }
    close(&mut open, 0);
    Ok(outline)
}

fn write(pdf: &mut ManduaPdf, source: &[u8], files: &[&[u8]]) -> Result<Vec<u8>, Problem> {
    let source: Value = serde_json::from_slice(source).map_err(|error| error.to_string())?;
    let mut document = Document::new();
    let mut parts = HashMap::new();
    let pages = list(&source, "pages");
    for described in pages {
        let size = Size::from_wh(number(&described["width"])?, number(&described["height"])?);
        let mut page = document.start_page_with(PageSettings::new(size.ok_or("no size")?));
        let items = list(described, "items");
        // It has to be closed also after a problem, or the engine panics.
        let drawn = {
            let mut painter = Page { surface: page.surface(), open: None, parts: &mut parts };
            let drawn = items.iter().try_for_each(|item| painter.draw(pdf, item, files));
            painter.close();
            drawn
        };
        drawn?;
        for item in items.iter().filter(|item| text(item, "kind") == "link") {
            let target = if let Some(page) = item["page"].as_u64() {
                if page as usize >= pages.len() {
                    return Err("no such page".into());
                }
                let place = Point::from_xy(0.0, number(&item["y"])?);
                Target::Destination(XyzDestination::new(page as usize, place).into())
            } else {
                Target::Action(Action::Link(LinkAction::new(text(item, "address").to_owned())))
            };
            let link = LinkAnnotation::new(rectangle(&item["at"])?, target);
            let alt = Some(text(item, "alt").to_owned()).filter(|alt| !alt.is_empty());
            let id = page.add_tagged_annotation(Annotation::new_link(link, alt));
            let part = item["part"].as_u64().ok_or("a link has no part")?;
            parts.entry(part).or_default().push(id);
        }
        page.finish();
    }
    let mut tree = TagTree::new();
    for one in list(&source, "structure") {
        if let Some(node) = structure(one, &mut parts)? {
            tree.push(node);
        }
    }
    if !parts.is_empty() {
        return Err("some parts are nowhere".into());
    }
    document.set_tag_tree(tree);
    document.set_outline(outline(list(&source, "outline"))?);
    document.set_metadata(
        Metadata::new()
            .title(text(&source, "title").to_owned())
            .language(text(&source, "lang").to_owned()),
    );
    document.finish().map_err(|error| format!("{error:?}"))
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct ManduaPdfSlice {
    data: *const u8,
    size: usize,
}

#[repr(C)]
pub struct ManduaPdfBuffer {
    data: *mut u8,
    size: usize,
}

impl ManduaPdfSlice {
    /// # Safety
    /// It has to be what the caller of C was asked for.
    unsafe fn bytes<'a>(self) -> &'a [u8] {
        if self.data.is_null() { &[] } else { unsafe { std::slice::from_raw_parts(self.data, self.size) } }
    }
}

unsafe fn slices<'a>(first: *const ManduaPdfSlice, count: usize) -> Vec<&'a [u8]> {
    if first.is_null() {
        return Vec::new();
    }
    let slices = unsafe { std::slice::from_raw_parts(first, count) };
    slices.iter().map(|slice| unsafe { slice.bytes() }).collect()
}

unsafe fn give(bytes: Vec<u8>, out: *mut ManduaPdfBuffer) {
    if out.is_null() {
        return;
    }
    let bytes = Box::leak(bytes.into_boxed_slice());
    unsafe { out.write(ManduaPdfBuffer { data: bytes.as_mut_ptr(), size: bytes.len() }) };
}

/// Does something with a stack that is large enough, and turns panics into problems.
fn safely<T: Send>(work: impl FnOnce() -> Result<T, Problem> + Send) -> Result<T, Problem> {
    std::thread::scope(|scope| {
        std::thread::Builder::new()
            .stack_size(STACK)
            .spawn_scoped(scope, work)
            .map_err(|error| error.to_string())?
            .join()
            .unwrap_or_else(|_| Err("the engine failed".into()))
    })
}

/// # Safety
/// See `mandua_pdf.h`, as with all of these.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_pdf_new(
    fonts: *const ManduaPdfSlice,
    count: usize,
    text_family: ManduaPdfSlice,
    code_family: ManduaPdfSlice,
    problem: *mut ManduaPdfBuffer,
) -> *mut ManduaPdf {
    let made = catch_unwind(|| {
        let files = unsafe { slices(fonts, count) }.into_iter().map(<[u8]>::to_vec).collect();
        let text = String::from_utf8_lossy(unsafe { text_family.bytes() });
        let code = String::from_utf8_lossy(unsafe { code_family.bytes() });
        ManduaPdf::new(files, &text, &code)
    });
    match made.unwrap_or_else(|_| Err(String::new())) {
        Ok(pdf) => Box::into_raw(Box::new(pdf)),
        Err(error) => {
            unsafe { give(error.into_bytes(), problem) };
            std::ptr::null_mut()
        }
    }
}

/// # Safety
/// See `mandua_pdf.h`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_pdf_free(pdf: *mut ManduaPdf) {
    if !pdf.is_null() {
        drop(unsafe { Box::from_raw(pdf) });
    }
}

/// # Safety
/// See `mandua_pdf.h`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_pdf_measure(
    pdf: *mut ManduaPdf,
    style: u32,
    text: ManduaPdfSlice,
) -> f32 {
    catch_unwind(AssertUnwindSafe(|| {
        let text = String::from_utf8_lossy(unsafe { text.bytes() });
        unsafe { &mut *pdf }.measure(style, &text)
    }))
    .unwrap_or(0.0)
}

/// # Safety
/// See `mandua_pdf.h`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_pdf_extent(
    pdf: *mut ManduaPdf,
    file: ManduaPdfSlice,
    width: *mut f32,
    height: *mut f32,
) -> i32 {
    let (pdf, file) = unsafe { (&mut *pdf, file.bytes()) };
    let size = safely(move || {
        if let Ok(image) = image(file) {
            let (width, height) = image.size();
            return Ok((width as f32, height as f32));
        }
        let svg = std::str::from_utf8(file).map_err(|error| error.to_string())?;
        let size = pdf.drawing(svg)?.size();
        Ok((size.width(), size.height()))
    });
    let Ok(size) = size else { return 1 };
    unsafe {
        width.write(size.0);
        height.write(size.1);
    }
    0
}

/// # Safety
/// See `mandua_pdf.h`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_pdf_write(
    pdf: *mut ManduaPdf,
    document: ManduaPdfSlice,
    files: *const ManduaPdfSlice,
    count: usize,
    out: *mut ManduaPdfBuffer,
) -> i32 {
    let (pdf, document, files) = unsafe { (&mut *pdf, document.bytes(), slices(files, count)) };
    let (status, bytes) = match safely(move || write(pdf, document, &files)) {
        Ok(bytes) => (0, bytes),
        Err(problem) => (1, problem.into_bytes()),
    };
    unsafe { give(bytes, out) };
    status
}

/// # Safety
/// See `mandua_pdf.h`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_pdf_missing(pdf: *mut ManduaPdf, out: *mut ManduaPdfBuffer) {
    let missing = std::mem::take(unsafe { &mut (*pdf).missing });
    let letters: Vec<String> = missing.into_iter().collect();
    unsafe { give(letters.join(" ").into_bytes(), out) };
}

/// # Safety
/// See `mandua_pdf.h`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mandua_pdf_release(buffer: ManduaPdfBuffer) {
    if !buffer.data.is_null() {
        let slice = std::ptr::slice_from_raw_parts_mut(buffer.data, buffer.size);
        drop(unsafe { Box::from_raw(slice) });
    }
}

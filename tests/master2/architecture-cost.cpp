// SPDX-License-Identifier: GPL-2.0-or-later
// Optional single-threaded benchmark for Linux x86-64 static builds.
// See docs/master2/dependencies.md for linker flags and interpretation.
#include "config.h"
#include "ByteStream.h"
#include "DjVmDir.h"
#include "DjVuPalette.h"
#include "DjVuText.h"
#include "GBitmap.h"
#include "GMapAreas.h"
#include "GPixmap.h"
#include "IW44Image.h"
#include "XMLTags.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

static size_t calls, bytes;
extern "C" void *__real__Znwm(size_t);
extern "C" void *__real__Znam(size_t);

extern "C" void *__wrap__Znwm(size_t n)
{
  ++calls;
  bytes += n;
  return __real__Znwm(n);
}

extern "C" void *__wrap__Znam(size_t n)
{
  ++calls;
  bytes += n;
  return __real__Znam(n);
}

namespace {
template<class Run, class Prepare>
void measure(const char *name, Run run, Prepare prepare)
{
  using Clock = std::chrono::steady_clock;
  prepare();
  const unsigned result = run();
  double samples[11];
  size_t allocations = 0, requested = 0;
  for (auto &us : samples)
    {
      prepare();
      calls = bytes = 0;
      const auto begin = Clock::now();
      const unsigned observed = run();
      us = std::chrono::duration<double, std::micro>(Clock::now()-begin).count();
      if (observed != result)
        std::abort();
      allocations += calls;
      requested += bytes;
    }
  std::sort(samples, samples+11);
  std::printf("%-16s %9u %12.1f %11zu %13zu\n", name, result, samples[5],
              allocations/11, requested/11);
}

template<class Run>
void measure(const char *name, Run run)
{
  measure(name, run, [] {});
}

void directory()
{
  using File = DjVmDir::File;
  GP<File> files[4096];
  for (int i = 0; i < 4096; ++i)
    {
      const GUTF8String id(i);
      files[i] = File::create(id, id, id, i%4 ? File::PAGE : File::INCLUDE);
    }
  measure("append", [&] {
    GP<DjVmDir> dir = DjVmDir::create();
    for (const auto &file : files)
      dir->insert_file(file);
    return dir->get_pages_num();
  });

  GP<DjVmDir> pages = DjVmDir::create();
  for (const auto &file : files)
    if (file->is_page())
      pages->insert_file(file);
  measure("page-positions", [&] {
    unsigned checksum = 0;
    const int count = pages->get_pages_num();
    for (int i = 0; i < count; ++i)
      checksum += pages->get_page_pos(i);
    return checksum;
  });

  GP<DjVmDir> original = DjVmDir::create();
  const GUTF8String title(std::string(80, 'a').c_str());
  for (const auto &file : files)
    {
      file->set_title(title);
      original->insert_file(file);
    }
  GP<ByteStream> stream = ByteStream::create();
  original->encode(stream);
  measure("read-DIRM", [&] {
    stream->seek(0);
    GP<DjVmDir> dir = DjVmDir::create();
    dir->decode(stream);
    return dir->get_pages_num();
  });
}

void selection()
{
  GP<DjVuTXT> page = DjVuTXT::create();
  DjVuTXT::Zone &root = page->page_zone;
  const int rows = 80, columns = 40;
  page->textUTF8 = std::string(rows*columns, 'a').c_str();
  root.rect = GRect(0, 0, columns*12, rows*12);
  root.text_length = rows*columns;
  for (int row = 0; row < rows; ++row)
    {
      auto *line = root.append_child();
      line->ztype = DjVuTXT::LINE;
      line->text_start = row*columns;
      line->text_length = columns;
      line->rect = GRect(0, row*12, columns*12, 10);
      for (int col = 0; col < columns; ++col)
        {
          auto *word = line->append_child();
          word->ztype = DjVuTXT::WORD;
          word->text_start = line->text_start+col;
          word->text_length = 1;
          word->rect = GRect(col*12, row*12, 9, 10);
        }
    }
  const GRect middle(12*15+1, 0, 5, rows*12);
  GUTF8String text;
  measure("text-XML", [&] { return page->get_xmlText(rows*12).length(); });
  measure("zones", [&] {
    GList<DjVuTXT::Zone *> words;
    page->get_zones(DjVuTXT::WORD, &root, words);
    return words.size();
  });
  measure("selection", [&] { return page->find_text_in_rect(middle, text).size(); });
  measure("rectangles", [&] { return page->find_text_with_rect(middle, text).size(); });

  // Normalize from words upward on a fresh copy for each run.
  root.text_length = 0;
  for (GPosition pos = root.children; pos; ++pos)
    root.children[pos].text_length = 0;
  GP<DjVuTXT> copy;
  measure("normalize", [&] {
    copy->normalize_text();
    return copy->textUTF8.length();
  }, [&] { copy = page->copy(); });
}

void polygon()
{
  const int x[] = {0, 1, 2}, y[] = {0, 1, 0};
  GP<GMapPoly> p = GMapPoly::create(x, y, 3, true);
  for (int i = 3; i < 4096; ++i)
    p->add_vertex(i, i%2);
  measure("polygon-ANTa", [&] { return p->print().length(); });
  measure("polygon-XML", [&] { return p->get_xmltag(200).length(); });

  // Rebuild outside the measured interval because simplification mutates p.
  measure("compact", [&] {
    p->optimize_data();
    return p->get_points_num();
  }, [&] {
    p = GMapPoly::create(x, y, 3, true);
    for (int i = 1; i <= 2048; ++i)
      {
        p->add_vertex(i+2, 1);
        p->add_vertex(i+2, 1);
      }
    p->add_vertex(4096, 3);
  });
}

void colors()
{
  GP<DjVuPalette> pal = DjVuPalette::create();
  for (int i = 0; i < 16384; ++i)
    {
      const unsigned char color[] = {0, static_cast<unsigned char>(i >> 8),
                                     static_cast<unsigned char>(i)};
      pal->histogram_add(color, 1);
    }
  measure("palette", [&] { return pal->compute_palette(1); });
}

void elements()
{
  std::string xml = "<root>";
  for (int i = 0; i < 100; ++i)
    {
      xml += "<group>";
      for (int j = 0; j < 20; ++j)
        xml += "<item id=\"" + std::to_string(j) + "\">inner</item>tail";
      xml += "</group>";
    }
  xml += "</root>";
  auto input = ByteStream::create(xml.data(), xml.size());
  auto groups = lt_XMLTags::create(input)->get_Tags("group");
  measure("XML-index", [&] {
    GMap<GUTF8String, GP<lt_XMLTags> > table;
    lt_XMLTags::get_Maps("item", "id", groups, table);
    return table.size();
  });
}

void wavelets()
{
  const int w = 2048, h = 1536;
  auto pixels = GPixmap::create(h, w);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
      {
        GPixel &p = (*pixels)[y][x];
        p.r = (17*x + 11*y) & 255;
        p.g = (33*x + 21*y) & 255;
        p.b = (23*x + 9*y) & 255;
      }
  measure("IW44-full", [&] {
    return IW44Image::create_encode(*pixels, 0, IW44Image::CRCBfull)->get_memory_usage();
  });
}
}

int main()
{
  std::puts("operation           result    median_us   new_calls     new_bytes");
  directory();
  selection();
  polygon();
  colors();
  elements();
  wavelets();
  return 0;
}

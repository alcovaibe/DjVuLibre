#!/usr/bin/env python3
"""Read-only checks of historical functional requests using fresh copies of bundled or generated documents.
Run with LC_ALL=C.UTF-8 python3 cases.py /path/to/installed/prefix /path/to/source.
Requires Linux, Pillow, pdftotext and pdfinfo. Every DjVu being edited lives in a temporary directory.
"""
from pathlib import Path
import tempfile, subprocess, sys, os, shutil, statistics, time, xml.etree.ElementTree as ET
from PIL import Image,ImageDraw
prefix=Path(sys.argv[1]).resolve()
src=Path(sys.argv[2]).resolve()
os.environ.update(PATH=str(prefix/'bin')+':'+os.environ['PATH'],LD_LIBRARY_PATH=str(prefix/'lib')+':'+os.getenv('LD_LIBRARY_PATH',''),LC_ALL='C.UTF-8')
def run(*a, allow_fail=False):
    if a[0] not in ('pdfinfo','pdftotext'):
        assert Path(shutil.which(a[0])).parent==(prefix/'bin')
    return subprocess.run(a,check=not allow_fail,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=45)
def out(*a):
    return run(*a).stdout.decode().strip()
with tempfile.TemporaryDirectory() as temp:
    root=Path(temp).resolve()
    os.chdir(root)
    book=src/'doc/djvulibre-book-ru.djvu'
    for i in [173,174]:
        a=Image.new('RGB',(800,600),'white')
        ImageDraw.Draw(a).text((40,60),'Page '+str(i),font_size=25,fill='black')
        a.save(f'web1990gard_p{i}.jpg')
        run('c44',f'web1990gard_p{i}.jpg',f'web1990gard_p{i}.djvu')
    images=[]
    for i in range(2):
        a=Image.new('1',(400,400),'white')
        ImageDraw.Draw(a).rectangle((50+i*100,30,125+i*100,200),fill=0)
        images.append(a)
    images[0].save('two.tif',save_all=True,append_images=images[1:],dpi=(300,300))
    r=run('cjb2','two.tif','test3.djvu')
    print('#3 TIFF frames',Image.open('two.tif').n_frames,'DjVu pages',out('djvused','-e','n','test3.djvu'),'exit',r.returncode,'stderr bytes',len(r.stderr))
    for k,options in [('text',['--with-text']),('default',[])]:
        shutil.copyfile(book,'ru.djvu')
        run('djvutoxml',*options,'--page','1','ru.djvu','ru.xml')
        xml=ET.parse('ru.xml')
        r=run('djvuxmlparser','ru.xml',allow_fail=True)
        print('#4',k,'usemap',xml.find('.//OBJECT').get('usemap'),'MAP count',len(xml.findall('.//MAP')),'import exit',r.returncode,r.stderr.decode().splitlines()[:1])
    Path('blank.pbm').write_bytes(b'P1\n3 3\n0 0 0\n0 0 0\n0 0 0\n')
    run('cjb2','blank.pbm','blank.djvu')
    for s in ('foo-bar',r'foo\fbar'):
        Path('text.sed').write_text('select 1\nset-txt\n(page 0 0 1 1 (line 0 0 1 1 "'+s+'"))\n.\n')
        run('djvused','-s','-f','text.sed','blank.djvu')
        run('djvutoxml','blank.djvu','blank.xml')
        try:
            ET.parse('blank.xml')
            print('#7',s,'XML parses')
        except ET.ParseError as exc:
            print('#7',s,'contains decimal form feed reference', '&#12;' in Path('blank.xml').read_text(), 'XML fails',str(exc))
    r=run('djvm','-c',str(root/'-'),'web1990gard_p173.djvu',allow_fail=True)
    Path('stdout.djvu').write_bytes(r.stdout)
    print('#10 exit',r.returncode,'file created',Path('-').exists(),'stdout bytes',len(r.stdout),'pages in stdout',out('djvused','-e','n','stdout.djvu') if r.stdout else None)
    run('djvm','-c','test.djvu','web1990gard_p173.djvu','web1990gard_p174.djvu')
    run('djvutoxml','test.djvu','exported.xml')
    xml=Path('exported.xml').read_text()
    for i in [173,174]:
        xml=xml.replace('<HIDDENTEXT/>',f'<HIDDENTEXT><PAGECOLUMN><REGION><PARAGRAPH><LINE><WORD coords="40,86,180,60">Page-{i}</WORD></LINE></PARAGRAPH></REGION></PAGECOLUMN></HIDDENTEXT>',1)
    Path('with-ocr.xml').write_text(xml)
    run('djvuxmlparser','with-ocr.xml')
    print('#25 both page names with numeric suffixes imported',out('djvutxt','--page=1','test.djvu'),out('djvutxt','--page=2','test.djvu'))
    run('djvutoxml','test.djvu','ocr.xml')
    print('#12 exported words',[w.text for w in ET.parse('ocr.xml').findall('.//WORD')])
    djvutext=out('djvutxt','--page=1',book)
    run('ddjvu','-page=1','-format=pdf','-quality=85',book,'first.pdf')
    pdftext=out('pdftotext','first.pdf','-')
    print('#32 trimmed characters in source',len(djvutext),'in PDF',len(pdftext))
    for w in [150,450]:
        a=Image.new('RGB',(600,350),'white')
        d=ImageDraw.Draw(a)
        for i,col in enumerate(('red','blue','green')):
            d.rectangle((20,20+100*i,19+w,80+100*i),fill=col)
        a.save('sample.ppm')
        Path('out.ppm').unlink(missing_ok=True)
        Path('palette.djvu').unlink(missing_ok=True)
        r=run('cpaldjvu','-dpi','300','sample.ppm','palette.djvu',allow_fail=True)
        if r.returncode==0:
            z=run('ddjvu','-1','-format=ppm','palette.djvu','out.ppm',allow_fail=True)
            if z.returncode:
                print('#45 width',w,'cpaldjvu exit',r.returncode,'ddjvu exit',z.returncode,z.stderr.decode().splitlines()[:2])
                continue
            b=Image.open('out.ppm')
            print('#45 width',w,'source RGB',[a.getpixel((40,40+100*i)) for i in range(3)],'decoded RGB',[b.getpixel((40,40+100*i)) for i in range(3)])
        else: print('#45 width',w,'exit',r.returncode,r.stderr.decode().splitlines()[:1])
    for tool in ('djvutoxml','djvudump'):
        times=[]
        for i in range(4):
            t=time.perf_counter()
            r=run(tool,book)
            times.append(time.perf_counter()-t)
        print('#5',tool,'48 pages, output bytes',len(r.stdout),'wall ms median of three after warmup',round(statistics.median(times[1:])*1000,1))

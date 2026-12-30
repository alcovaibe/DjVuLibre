Summary: DjVu library, encoders and utilities
Name: djvulibre
Version: 3.5.30
Release: 1.master2%{?dist}
License: GPL
Group: Applications/Publishing
Source: %{name}-%{version}.tar.gz
URL: https://djvu.sourceforge.net/

BuildRequires: gcc-c++, make, libjpeg-devel, libtiff-devel

%description 

DjVu is a web-centric format and software platform for distributing documents
and images.  DjVu content downloads faster, displays and renders faster, looks
nicer on a screen, and consume less client resources than competing formats.
DjVu was originally developed at AT&T Labs-Research by Leon Bottou, Yann
LeCun, Patrick Haffner, and many others.  In March 2000, AT&T sold DjVu to
LizardTech Inc. who now distributes Windows/Mac plug-ins, and commercial
encoders (mostly on Windows)

In an effort to promote DjVu as a Web standard, the LizardTech management was
enlightened enough to release the reference implementation of DjVu under the
GNU GPL in October 2000.  DjVuLibre (which means free DjVu), is an enhanced
version of that code maintained by the original inventors of DjVu. It is
compatible with version 3.5 of the LizardTech DjVu software suite.

DjVulibre-3.5 contains:
- An up-to-date version of the C++ DjVu Reference Library.
- A full-fledged wavelet-based compressor for pictures. 
- A simple compressor for bitonal (black and white) scanned pages. 
- A compressor for palettized images (a la GIF/PNG). 
- A set of utilities to manipulate and assemble DjVu images and documents. 
- A set of decoders to convert DjVu to a number of other formats. 

%prep
%setup -q

%build
%configure --disable-static
make %{?_smp_mflags}

%install
make DESTDIR=%{buildroot} install
rm -f %{buildroot}%{_libdir}/libdjvulibre.la

%check
make check

%post 
# LIBS: Run ldconfig
/sbin/ldconfig
exit 0

%postun
# LIBS: Run ldconfig
/sbin/ldconfig
exit 0


%files
%defattr(-, root, root)
%license COPYING COPYRIGHT
%doc README NEWS doc
%{_bindir}/*
%{_libdir}/libdjvulibre.so*
%{_libdir}/pkgconfig/ddjvuapi.pc
%{_includedir}/libdjvu
%{_datadir}/djvu
%{_datadir}/icons/hicolor/*/mimetypes/image-vnd.djvu.*
%{_mandir}/man1/*.1*

%changelog
* Sun Feb 08 2015 Leon Bottou <leon@bottou.org> 3.5.27-1
- new release

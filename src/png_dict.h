/* png_dict.h — what the chunks of a PNG say besides the image, as codec_pack
 * writes them: size and name, no checksum. Part of the format: archives of PNG
 * files start from it. */
#ifndef DREA_PNG_DICT_H
#define DREA_PNG_DICT_H

static const char dict_png[] =
    "\0\0\0\x0c" "acTL\0\0\0\0\0\0\0\0\0\0\0\x1a" "fcTL\0\0\0\0\0\0\0\0eXIfMM\0*\0\0\0\x08\0\0\0\0eXIfII*\0\x08\0\0\0"
    "\0\0\0\0zTXtRaw profile type exif\0\0\0\0\0\0zTXtRaw profile type iptc\0\0\0\0\0\0zTXtRaw profile type xmp\0\0"
    "\0\0\0\0iTXtXML:com.adobe.xmp\0\0\0\0\0<?xpacket begin=\"\xef\xbb\xbf\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?>"
    "\0\0\0\0iCCPkcRGB\0\0\0\0\0\0iCCPDisplay\0\0\0\0\0\0iCCPicc\0\0\0\0\0\0iCCPPhotoshop ICC profile\0\0\0\0\0\0iCCPICC Profile\0\0"
    "\0\0\0\x1a" "tEXtTitle\0\0\0\0\0tEXtAuthor\0\0\0\0\0tEXtCopyright\0\0\0\0\0tEXtDescription\0\0\0\0\x18tEXtCreation Time\0"
    "\0\0\0\x14tEXtSoftware\0Greenshot\0\0\0\x19tEXtSoftware\0paint.net 4.0.5\0\0\0\x13tEXtSoftware\0Paint.NET v3.5"
    "\0\0\0\x15tEXtSoftware\0ImageMagick\0\0\0\x39tEXtSoftware\0Matplotlib version3.5.1, https://matplotlib.org/"
    "\0\0\0\x19tEXtSoftware\0gnome-screenshot\0\0\0\x12tEXtSoftware\0Shutter\0\0\0\x13tEXtSoftware\0GIMP 2.10"
    "\0\0\0\x19tEXtComment\0Created with GIMP\0\0\0\x1diTXtComment\0\0\0\0\0Created with GIMPW\x81\x0e\x17"
    "\0\0\0\x19tEXtSoftware\0Adobe ImageReadyq\xc9" "e<\0\0\0\x1atEXtSoftware\0Adobe Fireworks CS5"
    "\0\0\0\x09vpAg\0\0\0\0\0\0\0\0\0\0\0\0\x10" "caNv\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\x10tEXt"
    "\0\0\0\x03sBIT\x08\x08\x08\0\0\0\x04sBIT\x08\x08\x08\x08\0\0\0\x02sBIT\x08\x08"
    "\0\0\0\x09pHYs\0\0\x16%\0\0\x16%\x01\0\0\0\x09pHYs\0\0.#\0\0.#\x01\0\0\0\x09pHYs\0\0\x0a\xf0\0\0\x0a\xf0\x01"
    "\0\0\0\x09pHYs\0\0\x0b\x12\0\0\x0b\x12\x01\0\0\0\x09pHYs\0\0\x0e\xc3\0\0\x0e\xc3\x01\0\0\0\x09pHYs\0\0\x0e\xc4\0\0\x0e\xc4\x01"
    "\0\0\0\x07tIME\x07\xe8\x04\x0f\x0e\x04\x0c\0\0\0\x06" "bKGD\0\0\0\0\0\0\0\0\0\x02" "bKGD\0\xff\0\0\0\x01" "bKGD\0"
    "\0\0\0\x04gAMA\0\0\xb1\x8f\x0b\xfc" "a\x05\0\0\0\x01sRGB\0\xae\xce\x1c\xe9\0\0\0\x04gAMA\0\0\xb1\x8f"
    "\0\0\0 cHRM\0\0z&\0\0\x80\x84\0\0\xfa\0\0\0\x80\xe8\0\0u0\0\0\xea`\0\0:\x98\0\0\x17p\0\0\0\x06" "bKGD\0\xff\0\xff\0\xff"
    "\0\0\0\x09pHYs\0\0\x0b\x13\0\0\x0b\x13\x01\0\0\0\0IDAT"
    "\0\0\0%tEXtdate:create\0" "2024-04-15T14:04:12+00:00\0\0\0%tEXtdate:modify\0" "2024-04-15T14:04:12+00:00"
    "\0\0\0(tEXtdate:timestamp\0" "2023-02-16T15:06:52+00:00\0\0\0\x19tEXtSoftware\0www.inkscape.org"
    "\0\0\0\rIHDR\0\0\3\0\0\0\2\0\x08\3\0\0\0\0\0\0\rIHDR\0\0\0\x10\0\0\0\x10\x08\6\0\0\0"
    "\0\0\0\rIHDR\0\0\0 \0\0\0 \x08\6\0\0\0\0\0\0\x01sRGB\0\0\0\0\x04gAMA\0\0\xb1\x8f\0\0\3\0PLTE"
    "\0\0\0\x09pHYs\0\0\x0b\x13\0\0\x0b\x13\x01\0\0\0\0IDAT\0\0\0\rIHDR\0\0\2\0\0\0\2\0\x08\2\0\0\0\0\0\0\0IDAT"
    "\0\0\0\rIHDR\0\0\0\x80\0\0\0\x80\x08\6\0\0\0\0\0\0\x01sRGB\0\0\0\0\x04sBIT\x08\x08\x08\x08\0\0\0\0IDAT";

#endif /* DREA_PNG_DICT_H */

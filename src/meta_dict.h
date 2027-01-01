/* meta_dict.h — what comes with the picture in a JPEG, where programs write the same
 * again and again: the fields of EXIF, the resources of Photoshop, the names of XMP,
 * and the two sets of Huffman codes that Photoshop always uses. Names, default values
 * and codes are as found in files of those programs, put in the order they come in;
 * nothing in here is the work of whoever made a picture. See THIRD_PARTY_NOTICES.md.
 * Part of the format: changing a byte orphans archives. */
#ifndef DREA_META_DICT_H
#define DREA_META_DICT_H

#include <stdint.h>

static const char dict_meta[] =
    /* marks: who wrote the file, and the density of its points */
    "\xff\xd8\xff\xe0\0\x10JFIF\0\1\1\1\0`\0`\0\0"
    "\xff\xd8\xff\xe0\0\x10JFIF\0\1\1\0\0\1\0\1\0\0"
    "\xff\xd8\xff\xe0\0\x10JFIF\0\1\1\1\1,\1,\0\0"
    "\xff\xd8\xff\xe0\0\x10JFIF\0\1\2\0\0d\0d\0\0\xff\xec\0\x11" "Ducky\0\1\0\4\0\0\0<\0\0\xff\xee\0\x0e" "Adobe\0d\xc0\0\0\0\1\xff\xdb\0\x84\0"
    "\xff\xd8\xff\xee\0\x0e" "Adobe\0d\0\0\0\0\0\xff\xdb\0C\0"
    "\xff\xd8\xff\xee\0\x0e" "Adobe\0d\0\0\0\0\2\xff\xdb\0\x84\0"
    "\xff\xd8\xff\xee\0\x0e" "Adobe\0d\x80\0\0\0\1\xff\xdb\0\x84\0"
    /* EXIF: the fields that come in this order nearly always */
    "\xff\xe1\0\0Exif\0\0MM\0*\0\0\0\x08\0\7\1\x12\0\3\0\0\0\1\0\1\0\0\1\x1a\0\5\0\0\0\1\0\0\0b\1\x1b\0\5\0\0\0\1\0\0\0j\1(\0\3\0\0\0\1\0\2\0\0\1" "1\0\2\0"
    "\0\0\x1c\0\0\0r\1" "2\0\2\0\0\0\x14\0\0\0\x8e\x87i\0\4\0\0\0\1\0\0\0\xa4\0\0\0\xd0\0\n\xfc\x80\0\0'\x10\0\n\xfc\x80\0\0'\x10" "Adobe Photoshop CS6 (Wi"
    "ndows)\0" "2012:01:01 12:00:00\0\0\0\0\3\xa0\1\0\3\0\0\0\1\0\1\0\0\xa0\2\0\4\0\0\0\1\0\0\4\0\xa0\3\0\4\0\0\0\1\0\0\3\0\0\0\0\0\0\6\1\3\0\3\0\0\0\1\0\6"
    "\0\0\1\x1a\0\5\0\0\0\1\0\0\1\x1e\1\x1b\0\5\0\0\0\1\0\0\1&\1(\0\3\0\0\0\1\0\2\0\0\2\1\0\4\0\0\0\1\0\0\1.\2\2\0\4\0\0\0\1\0\0\x10\0\0\0\0\0\0\0\0H\0\0\0"
    "\1\0\0\0H\0\0\0\1"
    "\xff\xe1\0\0Exif\0\0MM\0*\0\0\0\x08\0\n\1\x0f\0\2\0\0\0\6\0\0\0\x86\1\x10\0\2\0\0\0\x09\0\0\0\x8c\1\x12\0\3\0\0\0\1\0\1\0\0\1\x15\0\3\0\0\0\1\0\3\0\0\2"
    "\x13\0\3\0\0\0\1\0\1\0\0\x88%\0\4\0\0\0\1\0\0\x08\0"
    /* the resources of Photoshop, as they are when nobody touched them */
    "\xff\xed\0\0Photoshop 3.0\0"
    "8BIM\4\4\0\0\0\0\0\x0f\x1c\1Z\0\3\x1b%G\x1c\2\0\0\2\0\0\0"
    "8BIM\4%\0\0\0\0\0\x10\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
    "8BIM\4:\0\0\0\0\0\xe7\0\0\0\x10\0\0\0\1\0\0\0\0\0\0\0\x0bprintOutput\0\0\0\5\0\0\0\0PstSbool\1\0\0\0\0Inteenum\0\0\0\0Inte\0\0\0\0Clrm\0\0\0\x0fprintS"
    "ixteenBitbool\0\0\0\0\x0bprinterNameTEXT\0\0\0\1\0\0\0\0\0\x0fprintProofSetupObjc\0\0\0\x0c\0P\0r\0o\0o\0f\0 \0S\0e\0t\0u\0p\0\0\0\0\0\nproofSetup\0\0"
    "\0\1\0\0\0\0Bltnenum\0\0\0\x0c" "builtinProof\0\0\0\x09proofCMYK\0"
    "8BIM\4;\0\0\0\0\2/\0\0\0\x10\0\0\0\1\0\0\0\0\0\0\0\x12printOutputOptions\0\0\0\x17\0\0\0\0Cptnbool\0\0\0\0\0Clbrbool\0\0\0\0\0RgsMbool\0\0\0\0\0CrnCbo"
    "ol\0\0\0\0\0CntCbool\0\0\0\0\0Lblsbool\0\0\0\0\0Ngtvbool\0\0\0\0\0EmlDbool\0\0\0\0\0Intrbool\0\0\0\0\0BckgObjc\0\0\0\1\0\0\0\0\0\0RGBC\0\0\0\3\0\0\0\0"
    "Rd  doub@o\xe0\0\0\0\0\0\0\0\0\0Grn doub@o\xe0\0\0\0\0\0\0\0\0\0Bl  doub@o\xe0\0\0\0\0\0\0\0\0\0BrdTUntF#Rlt\0\0\0\0\0\0\0\0\0\0\0\0Bld UntF#Rlt\0\0\0"
    "\0\0\0\0\0\0\0\0\0RsltUntF#Pxl@R\0\0\0\0\0\0\0\0\0\nvectorDatabool\1\0\0\0\0PgPsenum\0\0\0\0PgPs\0\0\0\0PgPC\0\0\0\0LeftUntF#Rlt\0\0\0\0\0\0\0\0\0\0\0"
    "\0Top UntF#Rlt\0\0\0\0\0\0\0\0\0\0\0\0Scl UntF#Prc@Y\0\0\0\0\0\0\0\0\0\x10" "cropWhenPrintingbool\0\0\0\0\x0e" "cropRectBottomlong\0\0\0\0\0\0\0\x0c" "c"
    "ropRectLeftlong\0\0\0\0\0\0\0\x0d" "cropRectRightlong\0\0\0\0\0\0\0\x0b" "cropRectToplong\0\0\0\0\0"
    "8BIM\3\xed\0\0\0\0\0\x10\0H\0\0\0\1\0\2\0H\0\0\0\1\0\2"
    "8BIM\3\xed\0\0\0\0\0\x10\1,\0\0\0\1\0\2\1,\0\0\0\1\0\2"
    "8BIM\4&\0\0\0\0\0\x0e\0\0\0\0\0\0\0\0\0\0?\x80\0\0"
    "8BIM\4\x0d\0\0\0\0\0\4\0\0\0x"
    "8BIM\4\x0d\0\0\0\0\0\4\0\0\0\x1e"
    "8BIM\4\x19\0\0\0\0\0\4\0\0\0\x1e"
    "8BIM\3\xf3\0\0\0\0\0\x09\0\0\0\0\0\0\0\0\1\0"
    "8BIM\4\n\0\0\0\0\0\1\0\0"
    "8BIM'\x10\0\0\0\0\0\n\0\1\0\0\0\0\0\0\0\2"
    "8BIM\3\xf5\0\0\0\0\0H\0/ff\0\1\0lff\0\6\0\0\0\0\0\1\0/ff\0\1\0\xa1\x99\x9a\0\6\0\0\0\0\0\1\0" "2\0\0\0\1\0Z\0\0\0\6\0\0\0\0\0\1\0" "5\0\0\0\1\0-\0\0\0"
    "\6\0\0\0\0\0\1"
    "8BIM\3\xf8\0\0\0\0\0p\0\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\3\xe8\0\0\0\0\xff\xff\xff\xff\xff\xff"
    "\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\3\xe8\0\0\0\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff"
    "\xff\xff\xff\xff\3\xe8\0\0\0\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\3\xe8\0\0"
    "8BIM\4\0\0\0\0\0\0\2\0\1"
    "8BIM\4\2\0\0\0\0\0\4\0\0\0\0"
    "8BIM\4" "0\0\0\0\0\0\2\1\1"
    "8BIM\4-\0\0\0\0\0\6\0\6\0\0\0\1"
    "8BIM\4\x08\0\0\0\0\0\x10\0\0\0\1\0\0\2@\0\0\2@\0\0\0\0"
    "8BIM\4\x1e\0\0\0\0\0\4\0\0\0\0"
    "8BIM\4\x1a\0\0\0\0\3\x08\0\0\0\6\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\x0b\0U\0n\0t\0i\0t\0l\0e\0d\0-\0" "1\0\0\0\0\0\1\0\0\0\x10\0\0\0\1\0\0\0\0\0\0\0"
    "\0null\0\0\0\2\0\0\0\6boundsObjc\0\0\0\1\0\0\0\0\0\0Rct1\0\0\0\4\0\0\0\0Top long\0\0\0\0\0\0\0\0Leftlong\0\0\0\0\0\0\0\0Btomlong\0\0\0\0\0\0\0\0Rghtlo"
    "ng\0\0\0\0\0\0\0\6slicesVlLs\0\0\0\1Objc\0\0\0\1\0\0\0\0\0\5slice\0\0\0\x12\0\0\0\7sliceIDlong\0\0\0\0\0\0\0\7groupIDlong\0\0\0\0\0\0\0\6originenum\0\0"
    "\0\x0c" "ESliceOrigin\0\0\0\x0d" "autoGenerated\0\0\0\0Typeenum\0\0\0\nESliceType\0\0\0\0Img \0\0\0\6boundsObjc\0\0\0\1\0\0\0\0\0\0Rct1\0\0\0\4\0\0\0\0"
    "Top long\0\0\0\0\0\0\0\0Leftlong\0\0\0\0\0\0\0\0Btomlong\0\0\0\0\0\0\0\0Rghtlong\0\0\0\0\0\0\0\3urlTEXT\0\0\0\1\0\0\0\0\0\0nullTEXT\0\0\0\1\0\0\0\0\0\0"
    "MsgeTEXT\0\0\0\1\0\0\0\0\0\6altTagTEXT\0\0\0\1\0\0\0\0\0\x0e" "cellTextIsHTMLbool\1\0\0\0\x08" "cellTextTEXT\0\0\0\1\0\0\0\0\0\x09horzAlignenum\0\0\0\x0f"
    "ESliceHorzAlign\0\0\0\7default\0\0\0\x09vertAlignenum\0\0\0\x0f" "ESliceVertAlign\0\0\0\7default\0\0\0\x0b" "bgColorTypeenum\0\0\0\x11" "ESliceBGColor"
    "Type\0\0\0\0None\0\0\0\x09topOutsetlong\0\0\0\0\0\0\0\nleftOutsetlong\0\0\0\0\0\0\0\x0c" "bottomOutsetlong\0\0\0\0\0\0\0\x0brightOutsetlong\0\0\0\0"
    "8BIM\4(\0\0\0\0\0\x0c\0\0\0\2?\xf0\0\0\0\0\0\0"
    "8BIM\4\x11\0\0\0\0\0\1\1\0"
    "8BIM\4\x14\0\0\0\0\0\4\0\0\0\1"
    "8BIM\4\x0c\0\0\0\0\x10\0\0\0\0\1\0\0\0\xa0\0\0\0x\0\0\1\xe0\0\0\xe1\0\0\0\x0f\xe4\0\x18\0\1\xff\xd8\xff\xe0\0\x10JFIF\0\1\2\0\0H\0H\0\0\xff\xed\0\x0c" "A"
    "dobe_CM\0\1\xff\xee\0\x0e" "Adobe\0d\x80\0\0\0\1\xff\xdb\0\x84\0\x0c\x08\x08\x08\x09\x08\x0c\x09\x09\x0c\x11\x0b\n\x0b\x11\x15\x0f\x0c\x0c\x0f\x15\x18"
    "\x13\x13\x15\x13\x13\x18\x11\x0c\x0c\x0c\x0c\x0c\x0c\x11\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c\x0c"
    "\x0c\x0c\x0c\x0c\x0c\x0c"
    "8BIM\4!\0\0\0\0\0V\0\0\0\1\1\0\0\0\x10\0A\0d\0o\0b\0e\0 \0P\0h\0o\0t\0o\0s\0h\0o\0p\0\0\0\0\0\x14\0A\0d\0o\0b\0e\0 \0P\0h\0o\0t\0o\0s\0h\0o\0p\0 \0C\0"
    "S\0" "6\0\0\1"
    "8BIM\4\6\0\0\0\0\0\7\0\x08\0\0\0\1\1\0"
    "8BIM\4\6\0\0\0\0\0\x08\0\7\0\0\0\1\1\0"
    /* XMP: names, and the order they come in */
    "\xff\xe1\0\0http://ns.adobe.com/xap/1.0/\0<?xpacket begin=\"\xef\xbb\xbf\" id=\"W5M0MpCehiHzreSzNTczkc9d\"?> <x:xmpmeta xmlns:x=\"adobe:ns:meta/\" x:x"
    "mptk=\"Adobe XMP Core 5.3-c011 66.145661, 2012/02/06-14:56:27        \"> <rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\"> <rdf:Desc"
    "ription rdf:about=\"\" xmlns:xmp=\"http://ns.adobe.com/xap/1.0/\" xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:photoshop=\"http://ns.adobe.com/"
    "photoshop/1.0/\" xmlns:xmpMM=\"http://ns.adobe.com/xap/1.0/mm/\" xmlns:stEvt=\"http://ns.adobe.com/xap/1.0/sType/ResourceEvent#\" xmlns:stRef=\"http:/"
    "/ns.adobe.com/xap/1.0/sType/ResourceRef#\" xmlns:tiff=\"http://ns.adobe.com/tiff/1.0/\" xmlns:exif=\"http://ns.adobe.com/exif/1.0/\" xmlns:crs=\"http:"
    "//ns.adobe.com/camera-raw-settings/1.0/\" xmlns:xmpRights=\"http://ns.adobe.com/xap/1.0/rights/\" xmlns:pdf=\"http://ns.adobe.com/pdf/1.3/\" xmp:Creat"
    "orTool=\"Adobe Photoshop CS6 (Windows)\" xmp:CreateDate=\"2012-01-01T12:00:00+01:00\" xmp:ModifyDate=\"2012-01-01T12:00:00+01:00\" xmp:MetadataDate=\""
    "2012-01-01T12:00:00+01:00\" dc:format=\"image/jpeg\" photoshop:ColorMode=\"3\" photoshop:ICCProfile=\"sRGB IEC61966-2.1\" xmpMM:InstanceID=\"xmp.iid:\""
    " xmpMM:DocumentID=\"xmp.did:\" xmpMM:OriginalDocumentID=\"xmp.did:\"> <xmpMM:History> <rdf:Seq> <rdf:li stEvt:action=\"created\" stEvt:instanceID=\"xm"
    "p.iid:\" stEvt:when=\"2012-01-01T12:00:00+01:00\" stEvt:softwareAgent=\"Adobe Photoshop CS6 (Windows)\"/> <rdf:li stEvt:action=\"converted\" stEvt:par"
    "ameters=\"from image/png to image/jpeg\"/> <rdf:li stEvt:action=\"derived\" stEvt:parameters=\"converted from application/vnd.adobe.photoshop to image"
    "/jpeg\"/> <rdf:li stEvt:action=\"saved\" stEvt:instanceID=\"xmp.iid:\" stEvt:when=\"2012-01-01T12:00:00+01:00\" stEvt:softwareAgent=\"Adobe Photoshop "
    "CS6 (Windows)\" stEvt:changed=\"/\"/> </rdf:Seq> </xmpMM:History> <xmpMM:DerivedFrom stRef:instanceID=\"xmp.iid:\" stRef:documentID=\"xmp.did:\" stRef"
    ":originalDocumentID=\"xmp.did:\"/> <dc:title> <rdf:Alt> <rdf:li xml:lang=\"x-default\"></rdf:li> </rdf:Alt> </dc:title> <dc:creator> <rdf:Seq> <rdf:li"
    "></rdf:li> </rdf:Seq> </dc:creator> <dc:subject> <rdf:Bag> <rdf:li></rdf:li> </rdf:Bag> </dc:subject> </rdf:Description> </rdf:RDF> </x:xmpmeta>      "
    "                                                                                               \n                                                     "
    "                                               \n                                                                                                    \n"
    "<?xpacket end=\"w\"?>";

/* Huffman codes, for pictures and for the small ones in their resources. */
static const uint8_t dict_codes_a[] = {
    0xFF, 0xC4, 0x01, 0xA2, 0x00, 0x00, 0x00, 0x07, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x05, 0x03,
    0x02, 0x06, 0x01, 0x00, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x01, 0x00, 0x02, 0x02, 0x03, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x01, 0x00, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x10, 0x00, 0x02, 0x01, 0x03, 0x03, 0x02, 0x04, 0x02, 0x06,
    0x07, 0x03, 0x04, 0x02, 0x06, 0x02, 0x73, 0x01, 0x02, 0x03, 0x11, 0x04, 0x00, 0x05, 0x21, 0x12, 0x31, 0x41, 0x51, 0x06, 0x13, 0x61, 0x22, 0x71,
    0x81, 0x14, 0x32, 0x91, 0xA1, 0x07, 0x15, 0xB1, 0x42, 0x23, 0xC1, 0x52, 0xD1, 0xE1, 0x33, 0x16, 0x62, 0xF0, 0x24, 0x72, 0x82, 0xF1, 0x25, 0x43,
    0x34, 0x53, 0x92, 0xA2, 0xB2, 0x63, 0x73, 0xC2, 0x35, 0x44, 0x27, 0x93, 0xA3, 0xB3, 0x36, 0x17, 0x54, 0x64, 0x74, 0xC3, 0xD2, 0xE2, 0x08, 0x26,
    0x83, 0x09, 0x0A, 0x18, 0x19, 0x84, 0x94, 0x45, 0x46, 0xA4, 0xB4, 0x56, 0xD3, 0x55, 0x28, 0x1A, 0xF2, 0xE3, 0xF3, 0xC4, 0xD4, 0xE4, 0xF4, 0x65,
    0x75, 0x85, 0x95, 0xA5, 0xB5, 0xC5, 0xD5, 0xE5, 0xF5, 0x66, 0x76, 0x86, 0x96, 0xA6, 0xB6, 0xC6, 0xD6, 0xE6, 0xF6, 0x37, 0x47, 0x57, 0x67, 0x77,
    0x87, 0x97, 0xA7, 0xB7, 0xC7, 0xD7, 0xE7, 0xF7, 0x38, 0x48, 0x58, 0x68, 0x78, 0x88, 0x98, 0xA8, 0xB8, 0xC8, 0xD8, 0xE8, 0xF8, 0x29, 0x39, 0x49,
    0x59, 0x69, 0x79, 0x89, 0x99, 0xA9, 0xB9, 0xC9, 0xD9, 0xE9, 0xF9, 0x2A, 0x3A, 0x4A, 0x5A, 0x6A, 0x7A, 0x8A, 0x9A, 0xAA, 0xBA, 0xCA, 0xDA, 0xEA,
    0xFA, 0x11, 0x00, 0x02, 0x02, 0x01, 0x02, 0x03, 0x05, 0x05, 0x04, 0x05, 0x06, 0x04, 0x08, 0x03, 0x03, 0x6D, 0x01, 0x00, 0x02, 0x11, 0x03, 0x04,
    0x21, 0x12, 0x31, 0x41, 0x05, 0x51, 0x13, 0x61, 0x22, 0x06, 0x71, 0x81, 0x91, 0x32, 0xA1, 0xB1, 0xF0, 0x14, 0xC1, 0xD1, 0xE1, 0x23, 0x42, 0x15,
    0x52, 0x62, 0x72, 0xF1, 0x33, 0x24, 0x34, 0x43, 0x82, 0x16, 0x92, 0x53, 0x25, 0xA2, 0x63, 0xB2, 0xC2, 0x07, 0x73, 0xD2, 0x35, 0xE2, 0x44, 0x83,
    0x17, 0x54, 0x93, 0x08, 0x09, 0x0A, 0x18, 0x19, 0x26, 0x36, 0x45, 0x1A, 0x27, 0x64, 0x74, 0x55, 0x37, 0xF2, 0xA3, 0xB3, 0xC3, 0x28, 0x29, 0xD3,
    0xE3, 0xF3, 0x84, 0x94, 0xA4, 0xB4, 0xC4, 0xD4, 0xE4, 0xF4, 0x65, 0x75, 0x85, 0x95, 0xA5, 0xB5, 0xC5, 0xD5, 0xE5, 0xF5, 0x46, 0x56, 0x66, 0x76,
    0x86, 0x96, 0xA6, 0xB6, 0xC6, 0xD6, 0xE6, 0xF6, 0x47, 0x57, 0x67, 0x77, 0x87, 0x97, 0xA7, 0xB7, 0xC7, 0xD7, 0xE7, 0xF7, 0x38, 0x48, 0x58, 0x68,
    0x78, 0x88, 0x98, 0xA8, 0xB8, 0xC8, 0xD8, 0xE8, 0xF8, 0x39, 0x49, 0x59, 0x69, 0x79, 0x89, 0x99, 0xA9, 0xB9, 0xC9, 0xD9, 0xE9, 0xF9, 0x2A, 0x3A,
    0x4A, 0x5A, 0x6A, 0x7A, 0x8A, 0x9A, 0xAA, 0xBA, 0xCA, 0xDA, 0xEA, 0xFA,
};
static const uint8_t dict_codes_b[] = {
    0xFF, 0xDD, 0x00, 0x04, 0x00, 0x0A, 0xFF, 0xC4, 0x01, 0x3F, 0x00, 0x00, 0x01, 0x05, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x03, 0x00, 0x01, 0x02, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x01, 0x00, 0x01, 0x05, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x10, 0x00, 0x01, 0x04,
    0x01, 0x03, 0x02, 0x04, 0x02, 0x05, 0x07, 0x06, 0x08, 0x05, 0x03, 0x0C, 0x33, 0x01, 0x00, 0x02, 0x11, 0x03, 0x04, 0x21, 0x12, 0x31, 0x05, 0x41,
    0x51, 0x61, 0x13, 0x22, 0x71, 0x81, 0x32, 0x06, 0x14, 0x91, 0xA1, 0xB1, 0x42, 0x23, 0x24, 0x15, 0x52, 0xC1, 0x62, 0x33, 0x34, 0x72, 0x82, 0xD1,
    0x43, 0x07, 0x25, 0x92, 0x53, 0xF0, 0xE1, 0xF1, 0x63, 0x73, 0x35, 0x16, 0xA2, 0xB2, 0x83, 0x26, 0x44, 0x93, 0x54, 0x64, 0x45, 0xC2, 0xA3, 0x74,
    0x36, 0x17, 0xD2, 0x55, 0xE2, 0x65, 0xF2, 0xB3, 0x84, 0xC3, 0xD3, 0x75, 0xE3, 0xF3, 0x46, 0x27, 0x94, 0xA4, 0x85, 0xB4, 0x95, 0xC4, 0xD4, 0xE4,
    0xF4, 0xA5, 0xB5, 0xC5, 0xD5, 0xE5, 0xF5, 0x56, 0x66, 0x76, 0x86, 0x96, 0xA6, 0xB6, 0xC6, 0xD6, 0xE6, 0xF6, 0x37, 0x47, 0x57, 0x67, 0x77, 0x87,
    0x97, 0xA7, 0xB7, 0xC7, 0xD7, 0xE7, 0xF7, 0x11, 0x00, 0x02, 0x02, 0x01, 0x02, 0x04, 0x04, 0x03, 0x04, 0x05, 0x06, 0x07, 0x07, 0x06, 0x05, 0x35,
    0x01, 0x00, 0x02, 0x11, 0x03, 0x21, 0x31, 0x12, 0x04, 0x41, 0x51, 0x61, 0x71, 0x22, 0x13, 0x05, 0x32, 0x81, 0x91, 0x14, 0xA1, 0xB1, 0x42, 0x23,
    0xC1, 0x52, 0xD1, 0xF0, 0x33, 0x24, 0x62, 0xE1, 0x72, 0x82, 0x92, 0x43, 0x53, 0x15, 0x63, 0x73, 0x34, 0xF1, 0x25, 0x06, 0x16, 0xA2, 0xB2, 0x83,
    0x07, 0x26, 0x35, 0xC2, 0xD2, 0x44, 0x93, 0x54, 0xA3, 0x17, 0x64, 0x45, 0x55, 0x36, 0x74, 0x65, 0xE2, 0xF2, 0xB3, 0x84, 0xC3, 0xD3, 0x75, 0xE3,
    0xF3, 0x46, 0x94, 0xA4, 0x85, 0xB4, 0x95, 0xC4, 0xD4, 0xE4, 0xF4, 0xA5, 0xB5, 0xC5, 0xD5, 0xE5, 0xF5, 0x56, 0x66, 0x76, 0x86, 0x96, 0xA6, 0xB6,
    0xC6, 0xD6, 0xE6, 0xF6, 0x27, 0x37, 0x47, 0x57, 0x67, 0x77, 0x87, 0x97, 0xA7, 0xB7, 0xC7,
};

/* ITU-T T.81, annex K: how coarse the steps are at a quality of 50, row by row. The
 * library everyone uses makes those for other qualities from them. */
static const uint8_t dict_steps[2][64] = {
    {16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62, 18, 22, 37, 56,
     68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99},
    {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
     99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99},
};
static const uint8_t dict_quality[] = {75, 80, 85, 92, 94, 95, 100};

#endif /* DREA_META_DICT_H */

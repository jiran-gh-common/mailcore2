#include "MCWin32.h" // should be first include.

#include "MCAbstractPart.h"

#include <string.h>
#include <stdlib.h>
#include <libetpan/libetpan.h>
#include "MCData.h"
#include "MCAbstractMessagePart.h"
#include "MCAbstractMultipart.h"
#include "MCArray.h"

using namespace mailcore;

AbstractPart::AbstractPart()
{
    init();
}

AbstractPart::AbstractPart(AbstractPart * other)
{
    init();
    setUniqueID(other->mUniqueID);
    setFilename(other->mFilename);
    setMimeType(other->mMimeType);
    setCharset(other->mCharset);
    setContentID(other->mContentID);
    setContentLocation(other->mContentLocation);
    setContentDescription(other->mContentDescription);
    setInlineAttachment(other->mInlineAttachment);
    setAttachment(other->mAttachment);
    setPartType(other->mPartType);
    setContentTypeParameters(other->mContentTypeParameters);
}

void AbstractPart::init()
{
    mUniqueID = NULL;
    mFilename = NULL;
    mMimeType = NULL;
    mCharset = NULL;
    mContentID = NULL;
    mContentLocation = NULL;
    mContentDescription = NULL;
    mInlineAttachment = false;
    mAttachment = false;
    mPartType = PartTypeSingle;
    mContentTypeParameters = NULL;
}

AbstractPart::~AbstractPart()
{
    MC_SAFE_RELEASE(mUniqueID);
    MC_SAFE_RELEASE(mFilename);
    MC_SAFE_RELEASE(mMimeType);
    MC_SAFE_RELEASE(mCharset);
    MC_SAFE_RELEASE(mContentID);
    MC_SAFE_RELEASE(mContentLocation);
    MC_SAFE_RELEASE(mContentDescription);
    MC_SAFE_RELEASE(mContentTypeParameters);
}

String * AbstractPart::description()
{
    String * result = String::string();
    result->appendUTF8Format("<%s:%p\n", className()->UTF8Characters(), this);
    if (mFilename != NULL) {
        result->appendUTF8Format("filename: %s\n", mFilename->UTF8Characters());
    }
    if (mMimeType != NULL) {
        result->appendUTF8Format("mime type: %s\n", mMimeType->UTF8Characters());
    }
    if (mCharset != NULL) {
        result->appendUTF8Format("charset: %s\n", mCharset->UTF8Characters());
    }
    if (mContentID != NULL) {
        result->appendUTF8Format("content-ID: %s\n", mContentID->UTF8Characters());
    }
    if (mContentLocation != NULL) {
        result->appendUTF8Format("content-location: %s\n", mContentLocation->UTF8Characters());
    }
    if (mContentDescription != NULL) {
        result->appendUTF8Format("content-description: %s\n", mContentDescription->UTF8Characters());
    }
    result->appendUTF8Format("inline: %i\n", mInlineAttachment);
    result->appendUTF8Format("attachment: %i\n", mAttachment);
    if (mContentTypeParameters != NULL) {
        mc_foreachhashmapKeyAndValue(String, key, String, value, mContentTypeParameters) {
            result->appendUTF8Format("%s: %s\n", key->UTF8Characters(), value->UTF8Characters());
        }
    }
    result->appendUTF8Format(">");
    
    return result;
}

Object * AbstractPart::copy()
{
    return new AbstractPart(this);
}

PartType AbstractPart::partType()
{
    return mPartType;
}

void AbstractPart::setPartType(PartType type)
{
    mPartType = type;
}

String * AbstractPart::uniqueID()
{
    return mUniqueID;
}

void AbstractPart::setUniqueID(String * uniqueID)
{
    MC_SAFE_REPLACE_COPY(String, mUniqueID, uniqueID);
}

String * AbstractPart::filename()
{
    return mFilename;
}

void AbstractPart::setFilename(String * filename)
{
    MC_SAFE_REPLACE_COPY(String, mFilename, filename);
}

String * AbstractPart::mimeType()
{
    return mMimeType;
}

void AbstractPart::setMimeType(String * mimeType)
{
    MC_SAFE_REPLACE_COPY(String, mMimeType, mimeType);
}

String * AbstractPart::charset()
{
    return mCharset;
}

void AbstractPart::setCharset(String * charset)
{
    MC_SAFE_REPLACE_COPY(String, mCharset, charset);
}

String * AbstractPart::contentID()
{
    return mContentID;
}

void AbstractPart::setContentID(String * contentID)
{
    MC_SAFE_REPLACE_COPY(String, mContentID, contentID);
}

String * AbstractPart::contentLocation()
{
    return mContentLocation;
}

void AbstractPart::setContentLocation(String * contentLocation)
{
    MC_SAFE_REPLACE_COPY(String, mContentLocation, contentLocation);
}

String * AbstractPart::contentDescription()
{
    return mContentDescription;
}

void AbstractPart::setContentDescription(String * contentDescription)
{
    MC_SAFE_REPLACE_COPY(String, mContentDescription, contentDescription);
}

bool AbstractPart::isInlineAttachment()
{
    return mInlineAttachment;
}

void AbstractPart::setInlineAttachment(bool inlineAttachment)
{
    mInlineAttachment = inlineAttachment;
}

bool AbstractPart::isAttachment()
{
    return mAttachment;
}

void AbstractPart::setAttachment(bool attachment)
{
    mAttachment = attachment;
}

// RFC 2231 parameter value continuations / extended values.
// See https://tools.ietf.org/html/rfc2231

struct RFC2231Segment {
    int index;          // -1 for the single extended form "base*"
    bool extended;      // true when the parameter name ends with '*' (percent-encoded)
    const char * value;
};

static int compareRFC2231Segments(const void * a, const void * b)
{
    const struct RFC2231Segment * sa = (const struct RFC2231Segment *) a;
    const struct RFC2231Segment * sb = (const struct RFC2231Segment *) b;
    if (sa->index < sb->index)
        return -1;
    if (sa->index > sb->index)
        return 1;
    return 0;
}

// Parses "base*", "base*N" or "base*N*" (case-insensitive).
// Returns false when paramName is not an RFC 2231 form of baseName.
static bool parseRFC2231ParamName(const char * paramName, const char * baseName,
    int * pIndex, bool * pExtended)
{
    size_t baseLen = strlen(baseName);
    if (paramName == NULL || strncasecmp(paramName, baseName, baseLen) != 0)
        return false;
    const char * p = paramName + baseLen;
    if (* p != '*')
        return false;
    p ++;
    if (* p == '\0') {
        * pIndex = -1;
        * pExtended = true;
        return true;
    }
    if (* p < '0' || * p > '9')
        return false;
    int index = 0;
    while (* p >= '0' && * p <= '9') {
        if (index > 100000)
            return false;
        index = index * 10 + (* p - '0');
        p ++;
    }
    bool extended = false;
    if (* p == '*') {
        extended = true;
        p ++;
    }
    if (* p != '\0')
        return false;
    * pIndex = index;
    * pExtended = extended;
    return true;
}

static int hexValue(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;
    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;
    return -1;
}

// Appends value to data, decoding %XX sequences. Malformed sequences are kept as is.
static void appendPercentDecoded(Data * data, const char * value)
{
    const char * p = value;
    while (* p != '\0') {
        if (* p == '%') {
            int hi = hexValue(p[1]);
            int lo = (hi >= 0) ? hexValue(p[2]) : -1;
            if (hi >= 0 && lo >= 0) {
                char c = (char) ((hi << 4) | lo);
                data->appendBytes(&c, 1);
                p += 3;
                continue;
            }
        }
        data->appendBytes(p, 1);
        p ++;
    }
}

static bool isValidUTF8(Data * data)
{
    const unsigned char * p = (const unsigned char *) data->bytes();
    unsigned int length = data->length();
    unsigned int i = 0;
    while (i < length) {
        unsigned char c = p[i];
        unsigned int extra;
        if (c < 0x80)
            extra = 0;
        else if (c >= 0xC2 && c <= 0xDF)
            extra = 1;
        else if (c >= 0xE0 && c <= 0xEF)
            extra = 2;
        else if (c >= 0xF0 && c <= 0xF4)
            extra = 3;
        else
            return false;
        if (i + extra >= length)
            return false;
        for(unsigned int k = 1 ; k <= extra ; k ++) {
            if ((p[i + k] & 0xC0) != 0x80)
                return false;
        }
        i += extra + 1;
    }
    return true;
}

static bool isUTF8Charset(const char * charset)
{
    return (strcasecmp(charset, "utf-8") == 0) || (strcasecmp(charset, "utf8") == 0);
}

// Decodes the RFC 2231 form of parameter baseName ("filename" or "name") found in params.
// Returns NULL when no RFC 2231 form (base*, base*N, base*N*) is present.
static String * decodeRFC2231Parameter(struct mailimap_body_fld_param * params, const char * baseName)
{
    if (params == NULL || params->pa_list == NULL)
        return NULL;

    unsigned int count = 0;
    for(clistiter * cur = clist_begin(params->pa_list) ; cur != NULL ; cur = clist_next(cur)) {
        count ++;
    }
    if (count == 0)
        return NULL;

    struct RFC2231Segment * segments = (struct RFC2231Segment *) malloc(sizeof(* segments) * count);
    unsigned int segmentCount = 0;
    int singleIndex = -1;
    for(clistiter * cur = clist_begin(params->pa_list) ; cur != NULL ; cur = clist_next(cur)) {
        struct mailimap_single_body_fld_param * imap_param;
        imap_param = (struct mailimap_single_body_fld_param *) clist_content(cur);
        if (imap_param->pa_value == NULL)
            continue;
        int index;
        bool extended;
        if (!parseRFC2231ParamName(imap_param->pa_name, baseName, &index, &extended))
            continue;
        if (index == -1) {
            if (singleIndex == -1) {
                singleIndex = (int) segmentCount;
            }
            else {
                continue;
            }
        }
        segments[segmentCount].index = index;
        segments[segmentCount].extended = extended;
        segments[segmentCount].value = imap_param->pa_value;
        segmentCount ++;
    }

    if (segmentCount == 0) {
        free(segments);
        return NULL;
    }

    if (singleIndex != -1) {
        // "base*" carries the whole value: ignore any continuation.
        segments[0] = segments[singleIndex];
        segmentCount = 1;
    }
    else {
        // Don't rely on the order of the list: sort by section number.
        qsort(segments, segmentCount, sizeof(* segments), compareRFC2231Segments);
    }

    Data * decoded = Data::data();
    String * raw = String::string();
    char * charset = NULL;
    for(unsigned int i = 0 ; i < segmentCount ; i ++) {
        const char * value = segments[i].value;
        raw->appendUTF8Characters(value);
        if (!segments[i].extended) {
            decoded->appendBytes(value, (unsigned int) strlen(value));
            continue;
        }
        if (i == 0 && segments[i].index <= 0) {
            // First section: charset'language'encoded-value
            const char * firstQuote = strchr(value, '\'');
            const char * secondQuote = (firstQuote != NULL) ? strchr(firstQuote + 1, '\'') : NULL;
            if (secondQuote != NULL) {
                if (firstQuote > value) {
                    charset = strndup(value, (size_t) (firstQuote - value));
                }
                value = secondQuote + 1;
            }
        }
        appendPercentDecoded(decoded, value);
    }
    free(segments);

    // MailCore converts UTF-8 leniently (invalid bytes are dropped), so UTF-8 is validated first
    // to be able to fall back to the raw value.
    String * result = NULL;
    if (charset != NULL) {
        if (!isUTF8Charset(charset)) {
            result = decoded->stringWithCharset(charset);
        }
        free(charset);
    }
    if (result == NULL && isValidUTF8(decoded)) {
        result = decoded->stringWithCharset("utf-8");
    }
    if (result == NULL) {
        result = raw;
    }
    return result;
}

void AbstractPart::importIMAPFields(struct mailimap_body_fields * fields,
    struct mailimap_body_ext_1part * extension)
{
    // Filename priority: Content-Disposition filename* (RFC 2231) > Content-Disposition filename (RFC 2047)
    // > Content-Type name* (RFC 2231) > Content-Type name (RFC 2047).
    // Previously only the plain "filename"/"name" were used and RFC 2231 forms were dropped.
    const char * contentTypeName = NULL;
    String * contentTypeExtName = NULL;
    String * dispositionFilename = NULL;
    String * dispositionExtFilename = NULL;

    if (fields->bd_parameter != NULL) {
        clistiter * cur;
        
        for(cur = clist_begin(fields->bd_parameter->pa_list) ; cur != NULL ;
            cur = clist_next(cur)) {
            struct mailimap_single_body_fld_param * imap_param;
            
            imap_param = (struct mailimap_single_body_fld_param *) clist_content(cur);
            
            if (strcasecmp(imap_param->pa_name, "name") == 0) {
                contentTypeName = imap_param->pa_value;
            }
            else if (strcasecmp(imap_param->pa_name, "charset") == 0) {
                setCharset(String::stringByDecodingMIMEHeaderValue(imap_param->pa_value));
            }
            else {
                setContentTypeParameter(String::stringWithUTF8Characters(imap_param->pa_name),
                    String::stringByDecodingMIMEHeaderValue(imap_param->pa_value));
            }
        }
        // name*, name*N(*) stay in the content type parameters above (the app reads "NAME*").
        contentTypeExtName = decodeRFC2231Parameter(fields->bd_parameter, "name");
    }
    if (fields->bd_id != NULL) {
        char * contentid;
        size_t cur_token;
        int r;
        
        cur_token = 0;
        r = mailimf_msg_id_parse(fields->bd_id, strlen(fields->bd_id),
            &cur_token, &contentid);
        if (r == MAILIMF_NO_ERROR) {
            // msg id
            setContentID(String::stringWithUTF8Characters(contentid));
            free(contentid);
        }
    }
    if (fields->bd_description != NULL) {
        setContentDescription(String::stringWithUTF8Characters(fields->bd_description));
    }
    
    if (extension != NULL) {
        if (extension->bd_disposition != NULL) {
            if (strcasecmp(extension->bd_disposition->dsp_type, "inline") == 0) {
                setInlineAttachment(true);
            }
            else if (strcasecmp(extension->bd_disposition->dsp_type, "attachment") == 0) {
                setAttachment(true);
            }

            if (extension->bd_disposition->dsp_attributes != NULL) {
                clistiter * cur;
                
                for(cur = clist_begin(extension->bd_disposition->dsp_attributes->pa_list) ; cur != NULL ;
                    cur = clist_next(cur)) {
                    struct mailimap_single_body_fld_param * imap_param;
                    
                    imap_param = (struct mailimap_single_body_fld_param *) clist_content(cur);
                    
                    if (strcasecmp(imap_param->pa_name, "filename") == 0) {
                        String * filename = String::stringByDecodingMIMEHeaderValue(imap_param->pa_value);
                        if (filename != NULL && filename->length() > 0) {
                            dispositionFilename = filename;
                        }
                    }
                }
                dispositionExtFilename = decodeRFC2231Parameter(extension->bd_disposition->dsp_attributes, "filename");
            }
        }
        
        if (extension->bd_loc != NULL) {
            setContentLocation(String::stringWithUTF8Characters(extension->bd_loc));
        }
    }

    String * filename = NULL;
    if (dispositionExtFilename != NULL && dispositionExtFilename->length() > 0) {
        filename = dispositionExtFilename;
    }
    else if (dispositionFilename != NULL) {
        filename = dispositionFilename;
    }
    else if (contentTypeExtName != NULL && contentTypeExtName->length() > 0) {
        filename = contentTypeExtName;
    }
    else if (contentTypeName != NULL) {
        // Same as before: a plain "name" is applied even when it decodes to an empty string.
        filename = String::stringByDecodingMIMEHeaderValue(contentTypeName);
    }
    if (filename != NULL) {
        setFilename(filename);
    }
}

AbstractPart * AbstractPart::partForContentID(String * contentID)
{
    if (contentID->isEqual(mContentID)) {
        return this;
    }
    else {
        return NULL;
    }
}

AbstractPart * AbstractPart::partForUniqueID(String * uniqueID)
{
    if (uniqueID->isEqual(mUniqueID)) {
        return this;
    }
    else {
        return NULL;
    }
}

String * AbstractPart::decodedStringForData(Data * data)
{
    String *lowerMimeType = mMimeType ? mMimeType->lowercaseString() : NULL;
    
    if (lowerMimeType && lowerMimeType->hasPrefix(MCSTR("text/"))) {
        bool isHTML = lowerMimeType->isEqual(MCSTR("text/html"));
        return data->stringWithDetectedCharset(mCharset, isHTML);
    }
    else {
        return NULL;
    }
}

void AbstractPart::applyUniquePartID()
{
    Array * queue = new Array();
    queue->addObject(this);
    unsigned int queueIndex = 0;
    unsigned int identifier = 0;
    while (queueIndex < queue->count()) {
        AbstractPart * part = (AbstractPart *) queue->objectAtIndex(queueIndex);
        switch (part->partType()) {
            case PartTypeSingle:
                part->setUniqueID(String::stringWithUTF8Format("%u", identifier));
                identifier ++;
                break;
            case PartTypeMessage:
                queue->addObject(((AbstractMessagePart *) part)->mainPart());
                break;
            case PartTypeMultipartMixed:
            case PartTypeMultipartRelated:
            case PartTypeMultipartAlternative:
            case PartTypeMultipartSigned:
                queue->addObjectsFromArray(((AbstractMultipart *) part)->parts());
                break;
        }
        queueIndex ++;
    }
    queue->release();
}

HashMap * AbstractPart::serializable()
{
    HashMap * result = Object::serializable();
    
    if (uniqueID() != NULL) {
        result->setObjectForKey(MCSTR("uniqueID"), uniqueID());
    }
    if (filename() != NULL) {
        result->setObjectForKey(MCSTR("filename"), filename());
    }
    if (mimeType() != NULL) {
        result->setObjectForKey(MCSTR("mimeType"), mimeType());
    }
    if (charset() != NULL) {
        result->setObjectForKey(MCSTR("charset"), charset());
    }
    if (contentID() != NULL) {
        result->setObjectForKey(MCSTR("contentID"), contentID());
    }
    if (contentLocation() != NULL) {
        result->setObjectForKey(MCSTR("contentLocation"), contentLocation());
    }
    if (contentDescription() != NULL) {
        result->setObjectForKey(MCSTR("contentDescription"), contentDescription());
    }
    if (mInlineAttachment) {
        result->setObjectForKey(MCSTR("inlineAttachment"), MCSTR("1"));
    }
    if (mAttachment) {
        result->setObjectForKey(MCSTR("attachment"), MCSTR("1"));
    }
    String * partTypeStr;
    switch (mPartType) {
        default:
        case PartTypeSingle:
            partTypeStr = MCSTR("single");
            break;
        case PartTypeMessage:
            partTypeStr = MCSTR("message");
            break;
        case PartTypeMultipartMixed:
            partTypeStr = MCSTR("multipart/mixed");
            break;
        case PartTypeMultipartRelated:
            partTypeStr = MCSTR("multipart/related");
            break;
        case PartTypeMultipartAlternative:
            partTypeStr = MCSTR("multipart/alternative");
            break;
        case PartTypeMultipartSigned:
            partTypeStr = MCSTR("multipart/signed");
            break;
    }
    result->setObjectForKey(MCSTR("partType"), partTypeStr);
    
    return result;
}

void AbstractPart::importSerializable(HashMap * serializable)
{
    setUniqueID((String *) serializable->objectForKey(MCSTR("uniqueID")));
    setFilename((String *) serializable->objectForKey(MCSTR("filename")));
    setMimeType((String *) serializable->objectForKey(MCSTR("mimeType")));
    setCharset((String *) serializable->objectForKey(MCSTR("charset")));
    setContentID((String *) serializable->objectForKey(MCSTR("contentID")));
    setContentLocation((String *) serializable->objectForKey(MCSTR("contentLocation")));
    setContentDescription((String *) serializable->objectForKey(MCSTR("contentDescription")));
    String * value = (String *) serializable->objectForKey(MCSTR("inlineAttachment"));
    if (value != NULL) {
        if (value->intValue()) {
            setInlineAttachment(true);
        }
    }
    value = (String *) serializable->objectForKey(MCSTR("attachment"));
    if (value != NULL) {
        if (value->intValue()) {
            setAttachment(true);
        }
    }
    value = (String *) serializable->objectForKey(MCSTR("partType"));
    if (value != NULL) {
        if (value->isEqual(MCSTR("single"))) {
            setPartType(PartTypeSingle);
        }
        else if (value->isEqual(MCSTR("message"))) {
            setPartType(PartTypeMessage);
        }
        else if (value->isEqual(MCSTR("multipart/mixed"))) {
            setPartType(PartTypeMultipartMixed);
        }
        else if (value->isEqual(MCSTR("multipart/related"))) {
            setPartType(PartTypeMultipartRelated);
        }
        else if (value->isEqual(MCSTR("multipart/alternative"))) {
            setPartType(PartTypeMultipartAlternative);
        }
        else if (value->isEqual(MCSTR("multipart/signed"))) {
            setPartType(PartTypeMultipartSigned);
        }
    }
}

void AbstractPart::setContentTypeParameters(HashMap * parameters)
{
    MC_SAFE_REPLACE_COPY(HashMap, mContentTypeParameters, parameters);
}

Array * AbstractPart::allContentTypeParametersNames()
{
    if (mContentTypeParameters == NULL) {
        return Array::array();
    }
    return mContentTypeParameters->allKeys();
}

void AbstractPart::setContentTypeParameter(String * name, String * object)
{
    if (mContentTypeParameters == NULL) {
        mContentTypeParameters = new HashMap();
    }
    removeContentTypeParameter(name);
    mContentTypeParameters->setObjectForKey(name, object);
}

void AbstractPart::removeContentTypeParameter(String * name)
{
    if (mContentTypeParameters == NULL) {
        return;
    }
    mc_foreachhashmapKey(String, key, mContentTypeParameters) {
        if (key->isEqualCaseInsensitive(name)) {
            mContentTypeParameters->removeObjectForKey(key);
            break;
        }
    }
}

String * AbstractPart::contentTypeParameterValueForName(String * name)
{
    String * result = NULL;
    mc_foreachhashmapKey(String, key, mContentTypeParameters) {
        if (key->isEqualCaseInsensitive(name)) {
            result = (String *) mContentTypeParameters->objectForKey(key);
        }
    }
    return result;
}

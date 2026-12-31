// Memory-only decoder. Standalone images use a separate build and budget.
#include <stdint.h>
#include <stdio.h>
#include <setjmp.h>
#include <stdlib.h>
#include <string.h>
#include <png.h>
#include <jpeglib.h>

#ifdef FACET_STANDALONE_IMAGE
#define PIXEL_CAP 16777216u
#define FILE_CAP (72u<<20)
#else
#define PIXEL_CAP 4194304u
#define FILE_CAP (16u<<20)
#endif
enum { BAD=19, UNSUPPORTED=20, LIMIT=10 };
static int dimensions(unsigned w,unsigned h) {
    return w && h && w<=8192 && h<=8192 && (uint64_t)w*h<=PIXEL_CAP;
}
struct source {const unsigned char* p; size_t length;};
static void read_bytes(png_structp png,png_bytep dest,png_size_t n) {
    struct source* s=png_get_io_ptr(png);
    if(n>s->length) png_error(png,"short PNG");
    memcpy(dest,s->p,n);
    s->p+=n;
    s->length-=n;
}
static void png_fail(png_structp png,png_const_charp msg) {
    (void)msg;
    png_longjmp(png,1);
}
static int decode_png(const unsigned char* data,size_t size,unsigned* meta,
                      unsigned char* out,size_t capacity) {
    struct source input={data,size};
    png_structp png=png_create_read_struct(PNG_LIBPNG_VER_STRING,NULL,png_fail,png_fail);
    if(!png) return LIMIT;
    png_infop info=png_create_info_struct(png);
    if(!info) {png_destroy_read_struct(&png,NULL,NULL);return LIMIT;}
    if(setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png,&info,NULL);
        return BAD;
    }
    png_set_read_fn(png,&input,read_bytes);
    png_set_crc_action(png,PNG_CRC_ERROR_QUIT,PNG_CRC_ERROR_QUIT);
    png_set_user_limits(png,8192,8192);
    png_set_chunk_malloc_max(png,1<<20);
    png_set_chunk_cache_max(png,128);
    png_read_info(png,info);
    unsigned w=png_get_image_width(png,info),h=png_get_image_height(png,info);
    int type=png_get_color_type(png,info);
    int trns=png_get_valid(png,info,PNG_INFO_tRNS)!=0;
    meta[0]=w;meta[1]=h;meta[2]=(type&PNG_COLOR_MASK_ALPHA)!=0 || trns;
    int result=0;
    unsigned depth=png_get_bit_depth(png,info);
    unsigned interlace=png_get_interlace_type(png,info);
    if(!dimensions(w,h)) result=LIMIT;
#ifdef FACET_STANDALONE_IMAGE
    else if(depth==16 && (uint64_t)w*h>8388608) result=LIMIT;
    else if((depth!=8 && depth!=16) || interlace>1) result=UNSUPPORTED;
#ifndef PNG_READ_INTERLACING_SUPPORTED
    else if(interlace) result=UNSUPPORTED;
#endif
#else
    else if(depth!=8 || interlace) result=UNSUPPORTED;
#endif
    else if(out) {
        size_t stride=(size_t)w*4*(depth/8);
        if(capacity!=stride*h) png_error(png,"size");
        if(type==PNG_COLOR_TYPE_PALETTE) png_set_palette_to_rgb(png);
        if(type==PNG_COLOR_TYPE_GRAY || type==PNG_COLOR_TYPE_GRAY_ALPHA) png_set_gray_to_rgb(png);
        if(trns) png_set_tRNS_to_alpha(png);
        if(!meta[2]) png_set_add_alpha(png,depth==16?65535:255,PNG_FILLER_AFTER);
        int passes=1;
#if defined(FACET_STANDALONE_IMAGE) && defined(PNG_READ_INTERLACING_SUPPORTED)
        if(interlace) passes=png_set_interlace_handling(png);
#endif
        png_read_update_info(png,info);
        if(png_get_rowbytes(png,info)!=stride || png_get_bit_depth(png,info)!=depth)
            png_error(png,"layout");
        for(int pass=0;pass<passes;++pass)
            for(unsigned y=0;y<h;++y) png_read_row(png,out+y*stride,NULL);
        png_read_end(png,info);
        if(input.length) result=BAD;
    }
    png_destroy_read_struct(&png,&info,NULL);
    return result;
}

struct jpeg_errors {struct jpeg_error_mgr mgr; jmp_buf jump;};
static void jpeg_fail(j_common_ptr c) {longjmp(((struct jpeg_errors*)c->err)->jump,1);}
static void jpeg_warn(j_common_ptr c,int level) {if(level<0) jpeg_fail(c);}
static int decode_jpeg(struct jpeg_decompress_struct* c,const unsigned char* data,size_t size,
                       unsigned* meta,unsigned char* out,size_t capacity) {
    struct jpeg_errors errors;
    c->err=jpeg_std_error(&errors.mgr);
    errors.mgr.error_exit=jpeg_fail;
    errors.mgr.emit_message=jpeg_warn;
    if(setjmp(errors.jump)) {jpeg_destroy_decompress(c);return BAD;}
    jpeg_create_decompress(c);
    jpeg_mem_src(c,data,size);
    if(jpeg_read_header(c,TRUE)!=JPEG_HEADER_OK) jpeg_fail((j_common_ptr)c);
    unsigned w=c->image_width,h=c->image_height;
#ifdef FACET_STANDALONE_IMAGE
    meta[3]=(unsigned)c->num_components;
    if(jpeg_has_multiple_scans(c)) {jpeg_destroy_decompress(c);return UNSUPPORTED;}
#endif
    meta[0]=w;meta[1]=h;meta[2]=0;
    int result=0;
    if(!dimensions(w,h)) result=LIMIT;
    else if(c->data_precision!=8 || c->arith_code || (c->num_components!=1 && c->num_components!=3))
        result=UNSUPPORTED;
    else if(out) {
        c->out_color_space=JCS_RGB;
        if(capacity!=(size_t)w*h*4 || !jpeg_start_decompress(c) ||
           c->output_width!=w || c->output_height!=h || c->output_components!=3)
            jpeg_fail((j_common_ptr)c);
        unsigned char row[8192*3];
        JSAMPROW p=row;
        for(unsigned y=0;y<h;++y) {
            if(jpeg_read_scanlines(c,&p,1)!=1) jpeg_fail((j_common_ptr)c);
            for(unsigned x=0;x<w;++x) {
                unsigned char* dest=out+4*(y*w+x);
                memcpy(dest,row+x*3,3);
                dest[3]=255;
            }
        }
        if(!jpeg_finish_decompress(c) || c->src->bytes_in_buffer) result=BAD;
    }
    jpeg_destroy_decompress(c);
    return result;
}
int facet_pixels(int png,const unsigned char* data,size_t size,unsigned* meta,
                 unsigned char* out,size_t capacity) {
    if(!data || !meta || !size || size>FILE_CAP) return LIMIT;
    if(png) return decode_png(data,size,meta,out,capacity);
    struct jpeg_decompress_struct c={0};
    return decode_jpeg(&c,data,size,meta,out,capacity);
}

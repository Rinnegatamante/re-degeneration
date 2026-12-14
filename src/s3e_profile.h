#ifndef RDG_S3E_PROFILE_H
#define RDG_S3E_PROFILE_H
#ifdef RDG_S3E_PERF
void rdg_s3e_install(unsigned char *image);
void rdg_s3e_report(void);
#elif defined(RDG_S3E_DIRECT)
void rdg_s3e_install(unsigned char *image);
#define rdg_s3e_report() ((void)0)
#else
#define rdg_s3e_install(image) ((void)0)
#define rdg_s3e_report() ((void)0)
#endif
#endif

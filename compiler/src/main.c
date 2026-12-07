#define _POSIX_C_SOURCE 200809L
#include "lexer.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct { char name[128]; int slot, mutable; } Variable;
typedef struct {
    const char *src; FlLexer lexer; FlToken tok; FILE *out;
    Variable vars[256]; size_t var_count; int errors; unsigned label, string_id;
    char strings[128][1024]; size_t string_lengths[128];
} Parser;

static void next(Parser *p) { p->tok = fl_lexer_next(&p->lexer); }
static void error(Parser *p, const char *msg) {
    if (!p->errors++) fprintf(stderr,"error[E001]: %s at %u:%u\n",msg,p->tok.span.line,p->tok.span.column);
}
static int take(Parser *p, FlTokenKind k) { if(p->tok.kind!=k)return 0; next(p); return 1; }
static int require(Parser *p, FlTokenKind k) { if(take(p,k))return 1; error(p,"unexpected token"); return 0; }
static void semis(Parser *p) { while(take(p,FL_TOK_SEMICOLON)){} }
static int name_eq(Parser *p, FlToken t,const char *s) { return t.span.length==strlen(s)&&!memcmp(p->src+t.span.offset,s,t.span.length); }
static int lookup(Parser *p,FlToken t) { for(size_t i=p->var_count;i;i--) { Variable *v=&p->vars[i-1]; if(strlen(v->name)==t.span.length&&!memcmp(v->name,p->src+t.span.offset,t.span.length))return (int)i-1; } return -1; }
static int expr(Parser *p,int minp);
static int primary(Parser *p) {
    if(p->tok.kind==FL_TOK_INTEGER) { char n[80]; size_t len=p->tok.span.length; if(len>=sizeof n){error(p,"integer literal too long");return 0;} memcpy(n,p->src+p->tok.span.offset,len);n[len]=0; next(p); fprintf(p->out,"    mov rax, %s\n",n); return 1; }
    if(p->tok.kind==FL_TOK_IDENTIFIER) { FlToken t=p->tok; int i=lookup(p,t); next(p); if(i<0){error(p,"undefined variable");return 0;} fprintf(p->out,"    mov rax, [rbp-%d]\n",(i+1)*8); return 1; }
    if(take(p,FL_TOK_LPAREN)) { if(!expr(p,0)||!require(p,FL_TOK_RPAREN))return 0; return 1; }
    error(p,"expected integer expression"); return 0;
}
static int precedence(FlTokenKind k) { switch(k){case FL_TOK_EQUAL_EQUAL:case FL_TOK_BANG_EQUAL:case FL_TOK_LESS:case FL_TOK_LESS_EQUAL:case FL_TOK_GREATER:case FL_TOK_GREATER_EQUAL:return 1;case FL_TOK_PLUS:case FL_TOK_MINUS:return 2;case FL_TOK_STAR:case FL_TOK_SLASH:case FL_TOK_PERCENT:return 3;default:return -1;} }
static int expr(Parser *p,int minp) {
    if(take(p,FL_TOK_MINUS)){if(!expr(p,4))return 0;fprintf(p->out,"    neg rax\n");}
    else if(!primary(p))return 0;
    for(;;){FlTokenKind op=p->tok.kind;int prec=precedence(op);if(prec<minp)break;next(p);fprintf(p->out,"    push rax\n");if(!expr(p,prec+1))return 0;fprintf(p->out,"    mov rbx, rax\n    pop rax\n");
      switch(op){case FL_TOK_PLUS:fprintf(p->out,"    add rax, rbx\n");break;case FL_TOK_MINUS:fprintf(p->out,"    sub rax, rbx\n");break;case FL_TOK_STAR:fprintf(p->out,"    imul rax, rbx\n");break;case FL_TOK_SLASH:case FL_TOK_PERCENT:fprintf(p->out,"    cqo\n    idiv rbx\n");if(op==FL_TOK_PERCENT)fprintf(p->out,"    mov rax, rdx\n");break;default:fprintf(p->out,"    cmp rax, rbx\n");fprintf(p->out,"    set%s al\n    movzx rax, al\n",op==FL_TOK_EQUAL_EQUAL?"e":op==FL_TOK_BANG_EQUAL?"ne":op==FL_TOK_LESS?"l":op==FL_TOK_LESS_EQUAL?"le":op==FL_TOK_GREATER?"g":"ge");break;}}
    return 1;
}
static int statement(Parser *p) {
    if(p->tok.kind==FL_TOK_LET||p->tok.kind==FL_TOK_VAR){int mut=p->tok.kind==FL_TOK_VAR;next(p);if(p->tok.kind!=FL_TOK_IDENTIFIER){error(p,"expected variable name");return 0;}FlToken id=p->tok;if(lookup(p,id)>=0){error(p,"variable already declared");return 0;}char name[128];if(id.span.length>=sizeof name){error(p,"name too long");return 0;}memcpy(name,p->src+id.span.offset,id.span.length);name[id.span.length]=0;next(p);if(take(p,FL_TOK_COLON)){if(p->tok.kind!=FL_TOK_IDENTIFIER){error(p,"expected type name");return 0;} if(!name_eq(p,p->tok,"i32")&&!name_eq(p,p->tok,"i64")){error(p,"starter backend supports i32 and i64 only");return 0;}next(p);}if(!require(p,FL_TOK_EQUAL)||!expr(p,0))return 0;if(p->var_count==256){error(p,"too many variables");return 0;}p->vars[p->var_count]=(Variable){.slot=(int)p->var_count,.mutable=mut};strcpy(p->vars[p->var_count].name,name);p->var_count++;fprintf(p->out,"    mov [rbp-%zu], rax\n",p->var_count*8);return 1;}
    if(p->tok.kind==FL_TOK_IDENTIFIER&&name_eq(p,p->tok,"print")){next(p);if(!require(p,FL_TOK_LPAREN))return 0;if(p->tok.kind==FL_TOK_STRING){if(p->string_id>=128){error(p,"too many string literals");return 0;}size_t n=p->tok.span.length-2;if(n>=sizeof p->strings[0]){error(p,"string literal is too long");return 0;}size_t id=p->string_id++;memcpy(p->strings[id],p->src+p->tok.span.offset+1,n);p->strings[id][n]=0;p->string_lengths[id]=n;next(p);if(!require(p,FL_TOK_RPAREN))return 0;fprintf(p->out,"    lea rsi, [rel .Lstr%zu]\n    lea rdi, [rel .Lstrfmt]\n    xor eax, eax\n    call printf wrt ..plt\n",id);return 1;}if(!expr(p,0)||!require(p,FL_TOK_RPAREN))return 0;fprintf(p->out,"    mov rsi, rax\n    lea rdi, [rel .Lfmt]\n    xor eax, eax\n    call printf wrt ..plt\n");return 1;}
    if(p->tok.kind==FL_TOK_IDENTIFIER){FlToken id=p->tok;int i=lookup(p,id);next(p);if(!require(p,FL_TOK_EQUAL))return 0;if(i<0){error(p,"undefined variable");return 0;}if(!p->vars[i].mutable){error(p,"cannot assign to immutable let binding");return 0;}if(!expr(p,0))return 0;fprintf(p->out,"    mov [rbp-%d], rax\n",(i+1)*8);return 1;}
    if(p->tok.kind==FL_TOK_RETURN){next(p);if(p->tok.kind!=FL_TOK_RBRACE&&!expr(p,0))return 0;fprintf(p->out,"    leave\n    ret\n");return 1;}
    if(p->tok.kind==FL_TOK_IDENTIFIER&&name_eq(p,p->tok,"print")){next(p);if(!require(p,FL_TOK_LPAREN)||!expr(p,0)||!require(p,FL_TOK_RPAREN))return 0;fprintf(p->out,"    mov rsi, rax\n    lea rdi, [rel .Lfmt]\n    xor eax, eax\n    call printf wrt ..plt\n");return 1;}
    error(p,"unsupported statement in current compiler slice");return 0;
}
static int compile(Parser *p){next(p);if(!require(p,FL_TOK_MAIN)||!require(p,FL_TOK_LBRACE))return 0;fprintf(p->out,"default rel\nextern printf\nsection .text\nglobal main\nmain:\n    push rbp\n    mov rbp, rsp\n    sub rsp, 2048\n");while(p->tok.kind!=FL_TOK_RBRACE&&p->tok.kind!=FL_TOK_EOF&&!p->errors){semis(p);if(p->tok.kind==FL_TOK_RBRACE)break;statement(p);semis(p);}if(!require(p,FL_TOK_RBRACE)||p->tok.kind!=FL_TOK_EOF){if(!p->errors)error(p,"expected end of file");return 0;}fprintf(p->out,"    xor eax, eax\n    leave\n    ret\nsection .rodata\n.Lfmt: db 37, 108, 100, 10, 0\n.Lstrfmt: db 37, 115, 10, 0\n");for(size_t i=0;i<p->string_id;i++){fprintf(p->out,".Lstr%zu: db ",i);for(size_t j=0;j<p->string_lengths[i];j++)fprintf(p->out,"%s%u",j?", ":"",(unsigned char)p->strings[i][j]);if(p->string_lengths[i])fputs(", ",p->out);fputs("0\n",p->out);}return !p->errors;}
static char *read_source(const char *path,size_t *len){FILE*f=fopen(path,"rb");if(!f){fprintf(stderr,"flint: %s: %s\n",path,strerror(errno));return NULL;}fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);if(n<0){fclose(f);return NULL;}char*s=malloc((size_t)n+1);if(!s){fclose(f);return NULL;}*len=fread(s,1,(size_t)n,f);s[*len]=0;fclose(f);return s;}
static int run(char *const args[]){pid_t pid=fork();if(pid==0){execvp(args[0],args);perror(args[0]);_exit(127);}if(pid<0)return 127;int st;waitpid(pid,&st,0);return WIFEXITED(st)?WEXITSTATUS(st):128;}
int main(int argc,char **argv){if(argc==2&&(!strcmp(argv[1],"version")||!strcmp(argv[1],"--version"))){puts("FLINT 0.1.0");return 0;}if(argc==1||(argc==2&&(!strcmp(argv[1],"help")||!strcmp(argv[1],"--help")))){puts("Usage: flint <build|run|check|emit-asm> file.fl [-o output]");return 0;}if(argc<3){fprintf(stderr,"flint: missing command or source file\n");return 2;}const char*mode=argv[1],*input=argv[2],*output="a.out";for(int i=3;i+1<argc;i++)if(!strcmp(argv[i],"-o"))output=argv[++i];size_t len;char*src=read_source(input,&len);if(!src)return 1;FILE*f=tmpfile();if(!f){free(src);return 1;}Parser p={.src=src,.out=f};fl_lexer_init(&p.lexer,src,len);int ok=compile(&p);if(!ok){fclose(f);free(src);return 1;}if(!strcmp(mode,"check")){puts("FLINT check passed");fclose(f);free(src);return 0;}if(!strcmp(mode,"emit-asm")){rewind(f);int ch;while((ch=fgetc(f))!=EOF)putchar(ch);fclose(f);free(src);return 0;}char asmfile[]="/tmp/flint-XXXXXX",objfile[]="/tmp/flint-obj-XXXXXX";int a=mkstemp(asmfile),o=mkstemp(objfile);if(a<0||o<0){perror("flint temp file");return 1;}FILE*af=fdopen(a,"w");rewind(f);int ch;while((ch=fgetc(f))!=EOF)fputc(ch,af);fclose(af);fclose(f);close(o);char*na[]={"nasm","-f","elf64",asmfile,"-o",objfile,NULL};int rc=run(na);unlink(asmfile);if(rc){unlink(objfile);free(src);return rc;}char*link[]={"gcc","-no-pie",objfile,"-o",(char*)output,NULL};rc=run(link);unlink(objfile);free(src);if(rc)return rc;if(!strcmp(mode,"run")){char execpath[4096];const char *path=output;if(!strchr(output,'/')){snprintf(execpath,sizeof execpath,"./%s",output);path=execpath;}char*execargs[]={(char*)path,NULL};return run(execargs);}if(strcmp(mode,"build")){fprintf(stderr,"flint: unknown command '%s'\n",mode);return 2;}return 0;}

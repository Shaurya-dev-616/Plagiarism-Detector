#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define TOK_STR_LIT -1000
#define TOK_NUM_LIT -1001
#define MAX_TOKENS 50000

/* ---------- keyword tables ---------- */
static const char *kw_c[]={
"auto","break","case","char","const","continue","default","do","double","else",
"enum","extern","float","for","goto","if","int","long","register","return",
"short","signed","sizeof","static","struct","switch","typedef","union",
"unsigned","void","volatile","while","NULL",NULL};

static int keyword_id(const char *s){
    for(int i=0;kw_c[i];i++)
        if(!strcmp(s,kw_c[i])) return -(i+1);
    return 0;
}

/* ---------- var map ---------- */
typedef struct{char name[64];int id;}Var;

typedef struct{
    Var *arr;int sz,cap,next;
}Map;

static void map_init(Map *m){
    m->cap=64;m->sz=0;m->next=1;
    m->arr=malloc(sizeof(Var)*m->cap);
}

static int map_get(Map *m,const char *n){
    for(int i=0;i<m->sz;i++)
        if(!strcmp(m->arr[i].name,n)) return m->arr[i].id;

    if(m->sz>=m->cap){
        m->cap*=2;
        Var *tmp=realloc(m->arr,sizeof(Var)*m->cap);
        if(!tmp) exit(1);
        m->arr=tmp;
    }
    strncpy(m->arr[m->sz].name,n,63);
    m->arr[m->sz].name[63]='\0';
    m->arr[m->sz].id=m->next;
    m->next++;
    return m->arr[m->sz++].id;
}

/* ---------- strip comments ---------- */
static char *strip(const char *c){
    int n=strlen(c);
    char *o=malloc(n+1);
    int i=0,j=0;

    while(c[i]){
        if((c[i]=='"'||c[i]=='\'')){
            char q=c[i];o[j++]=c[i++];
            while(c[i]&&c[i]!=q){
                if(c[i]=='\\'&&c[i+1]) o[j++]=c[i++];
                o[j++]=c[i++];
            }
            if(c[i]) o[j++]=c[i++];
            continue;
        }
        if(c[i]=='/'&&c[i+1]&&c[i+1]=='*'){
            i+=2;
            while(c[i]&&!(c[i]=='*'&&c[i+1]=='/')){
                if(c[i]=='\n') o[j++]='\n';
                i++;
            }
            if(c[i]) i+=2;
            continue;
        }
        if(c[i]=='/'&&c[i+1]&&c[i+1]=='/'){
            while(c[i]&&c[i]!='\n') i++;
            continue;
        }
        o[j++]=c[i++];
    }
    o[j]=0;
    return o;
}

/* ---------- tokenize ---------- */
static int tokenize(const char *code,int **out){
    char *c=strip(code);
    int cap=1024,tc=0;
    int *t=malloc(sizeof(int)*cap);

    Map m; 
    map_init(&m);

    for(int i=0;c[i]&&tc<MAX_TOKENS;){
        if(tc>=cap){
            cap*=2;
            int *tmp=realloc(t,sizeof(int)*cap);
            if(!tmp) exit(1);
            t=tmp;
        }

        if(isspace(c[i])){i++;continue;}

        if(c[i]=='"'||c[i]=='\''){
            char q=c[i++];
            while(c[i]&&c[i]!=q){
                if(c[i]=='\\'&&c[i+1]) i++;
                i++;
            }
            if(c[i]) i++;
            t[tc++]=TOK_STR_LIT;
            continue;
        }

        if(isdigit(c[i])){
            while(isalnum(c[i])||c[i]=='.') i++;
            t[tc++]=TOK_NUM_LIT;
            continue;
        }

        if(isalpha(c[i])||c[i]=='_'){
            char b[64];int k=0;
            while(isalnum(c[i])||c[i]=='_'){
                if(k<63) b[k++]=c[i];
                i++;
            }
            b[k]=0;
            int id=keyword_id(b);
            t[tc++]=(id)?id:map_get(&m,b);
            continue;
        }

        t[tc++]=c[i++];
    }

    free(c);
    free(m.arr);
    *out=t;
    return tc;
}

/* ---------- LCS ---------- */
static int lcs(int *a,int n,int *b,int m){
    int *p=calloc(m+1,sizeof(int));
    int *c=calloc(m+1,sizeof(int));

    for(int i=1;i<=n;i++){
        for(int j=1;j<=m;j++){
            if(a[i-1]==b[j-1]) c[j]=p[j-1]+1;
            else c[j]=(p[j]>c[j-1])?p[j]:c[j-1];
        }
        int *tmp=p;
        p=c;
        c=tmp;
        memset(c,0,(m+1)*sizeof(int));
    }
    int r=p[m];
    free(p);
    free(c);
    return r;
}

/* ---------- similarity ---------- */
double sim(const char *c1,const char *c2){
    int *t1,*t2;
    int n=tokenize(c1,&t1);
    int m=tokenize(c2,&t2);

    int L=lcs(t1,n,t2,m);
    int mx=(n>m?n:m);

    double s=mx?((double)L/mx)*100:0;

    free(t1);
    free(t2);
    return s;
}

/* ---------- file read ---------- */
char *readf(const char *f){
    FILE *fp=fopen(f,"rb");
    if(!fp) return NULL;
    fseek(fp,0,2);
    long n=ftell(fp);
    rewind(fp);

    char *b=malloc(n+1);
    if(!b) return NULL;

    if(fread(b,1,n,fp)!=n){fclose(fp);free(b);return NULL;}
    b[n]=0;
    fclose(fp);
    return b;
}

int main(int c,char **v){
    if(c<3){printf("usage: %s f1 f2\n",v[0]);return 1;}

    char *a=readf(v[1]),*b=readf(v[2]);
    if(!a||!b){printf("file error\n");return 1;}

    printf("Similarity: %.2f%%\n",sim(a,b));

    free(a);
    free(b);
    return 0;
}
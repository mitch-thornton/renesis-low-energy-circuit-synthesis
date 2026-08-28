/* ---------------------------------------------------------------------------
 *  parse_isc.c -- ============================================================================
 *  Renesis: energy-aware reversible / adiabatic logic synthesis
 *
 *  parse_isc.c -- ISCAS-85 ".isc" netlist reader, BOTH dialects:
 *    (a) the original 1985 distribution style, with fanout-branch records
 *        ("<idx> <bname> from <stemname> [faults]") and fanin lists that
 *        wrap across continuation lines; and
 *    (b) the flattened sample style (no branches, one fanin line).
 *
 *  Author:      Mitchell A. Thornton
 *  Copyright:   (c) 2026 Clearpoint Research, LLC.  All rights reserved.
 *  Modified:    2026-08-27  (Renesis v92.6)
 *  Created:     Renesis v89.11 (earliest version token in file)
 *
 *  v92.6 (BUG-V92-07, user report): the previous reader took column 5 of
 *  EVERY record as the fanin count.  On a "from" record column 5 is a fault
 *  token, atoi(">sa1") == 0, so each branch became a BUF with no inputs and
 *  vsim_compute_tags dereferenced ins[0] == NULL.  Every original-dialect
 *  .isc crashed the vsim tools.  This rewrite mirrors revsynth.parse_isc /
 *  rs_parse_isc (rsynth_net.c): dispatch on the type token BEFORE reading
 *  numeric fields; resolve branch indices to their stem; consume fanin
 *  numbers until the declared count is met, however many lines they span.
 *  Fanout branches are collapsed to their stem (no BUF is emitted), exactly
 *  as the Python reference has always done.
 *
 *  Primary outputs: per the ISCAS-85 format description ("primary outputs
 *  always have a fanout of zero"), a non-input node is an output when its
 *  declared fanout is zero; the flattened dialect carries no reliable
 *  fanout column, so a node consumed by no other node is also an output
 *  (the revsynth.parse_isc rule, unchanged).
 *
 *  Header consistency (v92.6): the distribution headers self-declare the
 *  PI / PO counts.  When the parsed netlist disagrees, a prominent warning
 *  is printed.  This is a WARNING, not an error, because the mismatch can
 *  be a property of the FILE, not the reader: the 1985 encodings of c2670
 *  and c7552 declare 140 / 108 outputs but can only express 64 / 107
 *  (buried outputs, which the format cannot represent).  Use the .v or
 *  .bench version of those two circuits when the full output set matters.
 * --------------------------------------------------------------------------- */
#include "vsim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    int idx; char name[64]; VsimFunc func; int is_input;
    int nfo;                       /* declared fanout column */
    int nfi; int *fanin_idx;       /* declared fanin count + indices */
} Node;

typedef struct { int idx; char stem[64]; } Branch;

static int type_of(const char *s, VsimFunc *f, int *is_in){
    *is_in=0;
    if (!strcmp(s,"inpt")){ *is_in=1; return 1; }
    if (!strcmp(s,"and")) {*f=VSIM_AND;return 1;}   if (!strcmp(s,"nand")){*f=VSIM_NAND;return 1;}
    if (!strcmp(s,"or"))  {*f=VSIM_OR;return 1;}    if (!strcmp(s,"nor")) {*f=VSIM_NOR;return 1;}
    if (!strcmp(s,"xor")) {*f=VSIM_XOR;return 1;}   if (!strcmp(s,"xnor")){*f=VSIM_XNOR;return 1;}
    if (!strcmp(s,"not")) {*f=VSIM_NOT;return 1;}
    if (!strcmp(s,"buff")){*f=VSIM_BUF;return 1;}   if (!strcmp(s,"buf")) {*f=VSIM_BUF;return 1;}
    return 0;
}

static int all_digits_tok(const char *s){
    if (!*s) return 0;
    for (; *s; s++) if (!isdigit((unsigned char)*s)) return 0;
    return 1;
}
static int all_alpha_tok(const char *s){
    if (!*s) return 0;
    for (; *s; s++) if (!isalpha((unsigned char)*s)) return 0;
    return 1;
}

Vsim *vsim_parse_isc(const char *path){
    FILE *f=fopen(path,"r"); if(!f){ fprintf(stderr,"cannot open %s\n",path); return NULL; }
    Node *nodes=NULL; int nn=0, ncap=0;
    Branch *br=NULL;  int nb=0, bcap=0;
    int hdr_pi=-1, hdr_po=-1;      /* self-declared counts, if present */
    char line[8192];
    Node *pending=NULL; int need=0;

    while (fgets(line,sizeof line,f)){
        /* header stats live in comment lines; read them before stripping */
        {
            const char *c=line; while (*c && isspace((unsigned char)*c)) c++;
            if (*c=='*'){
                int v;
                if (strstr(c,"primary input")  && sscanf(strstr(c,"....."),"%*[.] %d",&v)==1) hdr_pi=v;
                if (strstr(c,"primary output") && sscanf(strstr(c,"....."),"%*[.] %d",&v)==1) hdr_po=v;
            }
        }
        char *star=strchr(line,'*'); if (star) *star=0;   /* strip comments */
        char *toks[256]; int nt=0;
        for (char *p=strtok(line," \t\r\n"); p && nt<256; p=strtok(NULL," \t\r\n")) toks[nt++]=p;
        if (nt==0) continue;

        /* continuation: while a record still needs fanin numbers, any line of
         * pure numbers feeds it (fanin lists wrap across lines). */
        if (need>0){
            int all_num=1;
            for (int a=0;a<nt;a++) if (!all_digits_tok(toks[a])) { all_num=0; break; }
            if (all_num){
                for (int a=0;a<nt && need>0;a++){
                    pending->fanin_idx[pending->nfi - need]=atoi(toks[a]);
                    need--;
                }
                if (!need) pending=NULL;
                continue;
            }
            /* a record line arrived early: abandon the remainder (Python
             * behaviour: it only consumes numeric lines) */
            need=0; pending=NULL;
        }

        /* record: "<idx> <name> <type> ..." -- the type token is alphabetic,
         * which no continuation line can be; names may themselves be numeric
         * (c2670 names its nets 1,2,3...), so dispatch on the TYPE token. */
        int is_rec = (nt>=3 && all_digits_tok(toks[0]) &&
                      (!all_digits_tok(toks[1]) || all_alpha_tok(toks[2])));
        if (!is_rec) continue;
        for (char *c=toks[2]; *c; c++) *c=(char)tolower((unsigned char)*c);

        if (!strcmp(toks[2],"from")){
            if (nb==bcap){ bcap=bcap?bcap*2:256; br=realloc(br,sizeof(Branch)*bcap); }
            br[nb].idx=atoi(toks[0]);
            snprintf(br[nb].stem,sizeof br[nb].stem,"%s", nt>3?toks[3]:"");
            nb++;
            continue;
        }
        VsimFunc fn=VSIM_BUF; int isin=0;
        if (!type_of(toks[2],&fn,&isin)) continue;
        if (nn==ncap){ ncap=ncap?ncap*2:256; nodes=realloc(nodes,sizeof(Node)*ncap); }
        Node *nd=&nodes[nn++];
        nd->idx=atoi(toks[0]);
        snprintf(nd->name,sizeof nd->name,"%s",toks[1]);
        nd->func=fn; nd->is_input=isin;
        nd->nfo = nt>3 ? atoi(toks[3]) : 0;
        nd->nfi = (!isin && nt>4) ? atoi(toks[4]) : 0;
        nd->fanin_idx=NULL;
        if (nd->nfi>0){
            nd->fanin_idx=malloc(sizeof(int)*nd->nfi);
            for (int a=0;a<nd->nfi;a++) nd->fanin_idx[a]=-1;
            pending=nd; need=nd->nfi;
        }
    }
    fclose(f);

    /* index maps over the shared line-number space (nodes AND branches) */
    int maxidx=0;
    for (int k=0;k<nn;k++) if (nodes[k].idx>maxidx) maxidx=nodes[k].idx;
    for (int k=0;k<nb;k++) if (br[k].idx>maxidx)    maxidx=br[k].idx;
    int *npos=malloc(sizeof(int)*(maxidx+1));      /* idx -> node ordinal   */
    int *bpos=malloc(sizeof(int)*(maxidx+1));      /* idx -> branch ordinal */
    for (int i=0;i<=maxidx;i++){ npos[i]=-1; bpos[i]=-1; }
    for (int k=0;k<nn;k++) npos[nodes[k].idx]=k;
    for (int k=0;k<nb;k++) bpos[br[k].idx]=k;

    const char *base=strrchr(path,'/'); base=base?base+1:path;
    char nm[128]; snprintf(nm,sizeof nm,"%s",base); char *dot=strchr(nm,'.'); if(dot)*dot=0;
    Vsim *v=vsim_new(nm);

    int *netid=malloc(sizeof(int)*nn);
    for (int k=0;k<nn;k++) netid[k]=vsim_net(v, nodes[k].name);
    for (int k=0;k<nn;k++) if (nodes[k].is_input) vsim_add_input(v, nodes[k].name);

    /* stem lookup by NAME, for resolving branch records */
    char *consumed=calloc(nn,1);
    int bad_ref=0;
    for (int k=0;k<nn;k++){
        Node *nd=&nodes[k];
        if (nd->is_input) continue;
        int ins[512]; int ni=0;
        for (int j=0;j<nd->nfi && j<512;j++){
            int pidx = nd->fanin_idx ? nd->fanin_idx[j] : -1;
            if (pidx<0 || pidx>maxidx){ bad_ref++; continue; }
            int kk = npos[pidx];
            if (kk<0 && bpos[pidx]>=0){
                /* a fanout branch: resolve to its stem node by name */
                const char *stem = br[bpos[pidx]].stem;
                kk=-1;
                for (int s=0;s<nn;s++)
                    if (!strcmp(nodes[s].name,stem)){ kk=s; break; }
            }
            if (kk<0){ bad_ref++; continue; }
            ins[ni++]=netid[kk]; consumed[kk]=1;
        }
        vsim_add_gate(v, netid[k], nd->func, ins, ni, 0, NULL);
    }
    if (bad_ref)
        fprintf(stderr,"parse_isc: %s: %d fanin reference(s) could not be "
                "resolved and were dropped\n", path, bad_ref);

    /* primary outputs: declared fanout zero, or consumed by nothing */
    int po=0, pi=0;
    for (int k=0;k<nn;k++){
        if (nodes[k].is_input){ pi++; continue; }
        if (nodes[k].nfo==0 || !consumed[k]){ vsim_add_output(v, nodes[k].name); po++; }
    }

    /* header consistency (v92.6): loud, but a warning -- see file header */
    if ((hdr_pi>=0 && hdr_pi!=pi) || (hdr_po>=0 && hdr_po!=po)){
        fprintf(stderr,
          "parse_isc: WARNING: %s self-declares %d inputs / %d outputs but "
          "the netlist as encoded yields %d / %d.\n"
          "parse_isc:   (known for the 1985 c2670/c7552 encodings, whose "
          "buried outputs the .isc format cannot express;\n"
          "parse_isc:   use the .v or .bench version of those circuits when "
          "the full output set matters.)\n",
          path, hdr_pi, hdr_po, pi, po);
    }

    for (int k=0;k<nn;k++) free(nodes[k].fanin_idx);
    free(nodes); free(br); free(npos); free(bpos); free(netid); free(consumed);
    return v;
}

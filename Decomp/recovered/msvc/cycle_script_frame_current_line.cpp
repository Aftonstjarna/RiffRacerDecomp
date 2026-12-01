struct Code { int pad[3]; int* start; int pad2; int* lines; };
struct Script { char pad[6]; unsigned char flag; char pad2[9]; Code* code; };
struct Value { Script* script; int type; };
struct Frame { int pad; Value* value; int pad2; int* pc; };
struct Context {
    int pad[5]; Frame* current; int* pc;
    int __fastcall current_line(Frame* frame);
};
int __fastcall Context::current_line(Frame* frame) {
    Value* value = frame->value;
    if (value->type != 6 || value->script->flag) return -1;
    if (frame == current) frame->pc = pc;
    Code* code = value->script->code;
    int index = ((int)frame->pc - (int)code->start) >> 2;
    --index;
    if (index < 0) return -1;
    if (code->lines) return code->lines[index];
    return 0;
}

#include <GLES2/gl2.h>
#include <unistd.h>
long runtime_page_size(void) { return sysconf(_SC_PAGESIZE); }
const GLubyte *current_renderer(void) { return glGetString(GL_RENDERER); }

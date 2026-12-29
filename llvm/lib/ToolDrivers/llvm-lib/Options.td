include "llvm/Option/OptParser.td"

// lib.exe accepts options starting with either a dash or a slash.

// Flag that takes no arguments.
class F<string name> : Flag<["/", "-", "/?", "-?"], name>;

// Flag that takes one argument after ":".
class P<string name, string help> :
      Joined<["/", "-", "/?", "-?"], name#":">, HelpText<help>;

// Boolean flag which can be suffixed by ":no". Using it unsuffixed turns the
// flag on and using it suffixed by ":no" turns it off.
multiclass B<string name, string help_on, string help_off> {
  def "" : F<name>, HelpText<help_on>;
  def _no : F<name#":no">, HelpText<help_off>;
}

def ignore : P<"ignore", "Specify warning codes to ignore">;
def libpath: P<"libpath", "Object file search path">;

// Can't be called "list" since that's a keyword.
def lst    : F<"list">, HelpText<"List contents of .lib file on stdout">;
def lst_file : P<"list", "List contents of .lib file in this file">;
def extract : P<"extract", "Write a copy of this member (to the file of /out)">;
def remove : P<"remove", "Leave this member out">;
def out    : P<"out", "Path to file to write output">;
def deffile : P<"def", "def file to use to generate import library">;
// LIB-DEF-FROMOBJ: link /LIB /DEF without a file: import library + .exp from
// the /EXPORT directives of the objects (link.exe 14.51). /NAME names the
// DLL (LIBRARY in a .def wins); /EXPORT adds an export.
def deffile_bare : F<"def">, HelpText<"Build an import library from the exports of the input objects">;
def name : P<"name", "DLL name for /def (default: output name)">;
def export : P<"export", "Export a symbol (with /def)">;
def nativedeffile : P<"defArm64Native", "def file to use to generate native ARM64 symbols in ARM64EC import library">;

// /experimental:deterministic is the same (lib.exe 14.51, measured).
def repro : F<"Brepro">,
    HelpText<"With /def, write no time stamps: the same input gives the same files">;

// /Brepro:x is /Brepro with LNK4056 (lib.exe 14.51, measured).
def repro_arg : P<"Brepro", "">;

def linkrepro : P<"linkrepro",
    "Copy the inputs and a response file to this directory">;
def linkreprotarget : P<"linkreprotarget",
    "Do /linkrepro only if this is the name of the output">;
def linkreprofullpathrsp : P<"linkreprofullpathrsp",
    "Write a response file with the full paths of the inputs">;

def llvmlibthin : F<"llvmlibthin">,
    HelpText<"Make .lib point to .obj files instead of copying their contents">;

defm llvmlibindex : B<"llvmlibindex", "Write an index to the output (default)",
                      "Do not write an index to the output">;

def llvmlibempty : F<"llvmlibempty">,
    HelpText<"When given no contents, produce an empty .lib file">;

def machine: P<"machine", "Specify target platform">;

defm WX : B<"WX", "Treat warnings as errors",
            "Don't treat warnings as errors (default)">;
def WX_list : P<"WX", "Treat these warnings (nnnn[,nnnn]) as errors">;

def help : F<"help">;

// /?? and -?? must be before /? and -? to not confuse lib/Options.
def help_q : Flag<["/??", "-??", "/?", "-?"], "">, Alias<help>;

def verbose : F<"verbose">,
    HelpText<"Print the members written to the library">;

//==============================================================================
// The flags below do nothing. They are defined only for lib.exe compatibility.
//==============================================================================

def ltcg : F<"ltcg">;
def nodefaultlib: P<"nodefaultlib", "">;
def nodefaultlib_all: F<"nodefaultlib">;
def nologo : F<"nologo">;
def subsystem : P<"subsystem", "">;
def verbose_arg : P<"verbose", "">;
def include_arg : P<"include", "">;
def ltcg_arg : P<"ltcg", "">;
def libpath_bare : F<"libpath">;
def errorreport_bare : F<"errorreport">;
// /nologo:x is /nologo with LNK4056.
def nologo_arg : P<"nologo", "">;
// link.exe /LIB accepts these and ignores them (UnrealBuildTool passes them).
def errorreport : P<"errorreport", "">;
def experimental : P<"experimental", "">;
def d2 : P<"d2", "">;

// Without its value each of these is LNK1146.
class Bare<string name> : F<name>;
def experimental_bare : Bare<"experimental">;
def export_bare : Bare<"export">;
def extract_bare : Bare<"extract">;
def ignore_bare : Bare<"ignore">;
def include_bare : Bare<"include">;
def machine_bare : Bare<"machine">;
def name_bare : Bare<"name">;
def out_bare : Bare<"out">;
def remove_bare : Bare<"remove">;
def subsystem_bare : Bare<"subsystem">;

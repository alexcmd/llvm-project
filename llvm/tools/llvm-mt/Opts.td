include "llvm/Option/OptParser.td"

class F<string name, string help> : Flag<["/", "-"], name>, HelpText<help>;

// An option with a value after ":". mt.exe refuses it without one, with and
// without the ":"; it also refuses "/outx".
multiclass V<string name, string metavar, string help> {
  def "" : Joined<["/", "-"], name#":">, HelpText<help>, MetaVarName<metavar>;
  def _bare : Flag<["/", "-"], name>;
}

def manifest : F<"manifest", "The manifests to merge: one or more file names after this option">;
defm identity : V<"identity", "<identity>", "The assembly identity: \"name, version=..., processorArchitecture=..., type=...\"">;
defm rgs : V<"rgs", "<file>", "Not supported (an error)">;
defm tlb : V<"tlb", "<file>", "Not supported (an error)">;
defm winmd : V<"winmd", "<file>", "Not supported (an error)">;
defm dll : V<"dll", "<file>", "The DLL that /rgs, /tlb and /winmd describe">;
defm replacements : V<"replacements", "<file>", "Values for the replaceable strings of the /rgs file">;
defm managed_assembly_name : V<"managedassemblyname", "<file>", "Not supported (an error)">;
def no_dependency : F<"nodependency", "With /managedassemblyname">;
def category : F<"category", "With /managedassemblyname">;
def no_logo : F<"nologo", "No effect as this tool never writes copyright data.  Included for parity">;
defm out : V<"out", "<file>", "Name of the output manifest.  /hashupdate on a single manifest without an output updates that file in place">;
defm input_resource : V<"inputresource", "<file>", "Start from a manifest in an executable image: file[;[#]ID], ID 1 by default">;
defm output_resource : V<"outputresource", "<file>", "Write the manifest into an executable image: file[;[#]ID], ID 1 by default">;
defm update_resource : V<"updateresource", "<file>", "/inputresource and /outputresource with the same operand">;
def hash_update : Joined<["/", "-"], "hashupdate:">, HelpText<"Update the hashes of the <file> elements; the files are in this directory">, MetaVarName<"<directory>">;
def hash_update_bare : F<"hashupdate", "The same; the files are next to the output manifest">;
def validate_manifest : F<"validate_manifest", "Check that the manifest can be parsed">;
def validate_file_hashes : Joined<["/", "-"], "validate_file_hashes:">, HelpText<"Check the hashes of the <file> elements; the files are in this directory">, MetaVarName<"<directory>">;
def validate_file_hashes_bare : F<"validate_file_hashes", "The same; the files are next to the manifest">;
def canonicalize : F<"canonicalize", "Write the attributes in the order of canonical XML">;
def check_for_duplicates : F<"check_for_duplicates", "Refuse a manifest with two <file> elements of the same name">;
def make_cdfs : F<"makecdfs", "Write a catalog definition file (.cdf) for the manifest">;
def notify_update : F<"notify_update", "Exit with a special exit code if the output file has changed">;
def verbose : F<"verbose", "No effect">;
def help : Flag<["/", "-"], "?">;
def help_long : Flag<["/", "-"], "help">, Alias<help>;
def h : Flag<["/", "-"], "h">, Alias<help>;

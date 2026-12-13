// Maps where the eboot uses given strings and compare constants, one line per hit, for headless Ghidra.
// Args (any order):
//   strings:FILE  lines "0xADDR<TAB>label": prints "STR <label> <from> <function entry> <function name>"
//                 for each reference to exactly that address.
//   imm:V+V+...   prints "IMM <value> <from> <function entry> <function name>" for each CMP instruction
//                 with that scalar operand (hex 0x.. or decimal).
//   callers:A+A   prints "CALLER <callee entry> <caller entry> <caller name>" for each function calling A.
// @category SIF
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.scalar.Scalar;
import ghidra.program.model.symbol.Reference;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashSet;
import java.util.Set;

public class MapRefs extends GhidraScript {
    private String where(Address from) {
        Function f = getFunctionContaining(from);
        return from + " " + (f == null ? "- -" : f.getEntryPoint() + " " + f.getName());
    }

    @Override
    public void run() throws Exception {
        for (String arg : getScriptArgs()) {
            int eq = arg.indexOf(':'); // headless Ghidra splits arguments at "=" and ","
            String key = arg.substring(0, eq), val = arg.substring(eq + 1);
            if (key.equals("strings")) {
                for (String line : Files.readAllLines(Path.of(val))) {
                    String[] p = line.trim().split("\t", 2);
                    if (p.length < 2) continue;
                    for (Reference r : getReferencesTo(toAddr(p[0])))
                        println("STR " + p[1] + " " + where(r.getFromAddress()));
                }
            } else if (key.equals("imm")) {
                Set<Long> want = new HashSet<>();
                for (String v : val.split("[,+]")) want.add(Long.decode(v));
                for (Instruction in : currentProgram.getListing().getInstructions(true)) {
                    if (!in.getMnemonicString().startsWith("CMP")) continue;
                    for (int i = 0; i < in.getNumOperands(); i++) {
                        Scalar s = in.getScalar(i);
                        if (s != null && want.contains(s.getUnsignedValue()))
                            println("IMM " + s.getUnsignedValue() + " " + where(in.getAddress()));
                    }
                }
            } else if (key.equals("callers")) {
                for (String a : val.split("[,+]")) {
                    Function callee = getFunctionAt(toAddr(a));
                    if (callee == null) continue;
                    for (Function c : callee.getCallingFunctions(monitor))
                        println("CALLER " + callee.getEntryPoint() + " " + c.getEntryPoint() + " " + c.getName());
                }
            }
        }
    }
}

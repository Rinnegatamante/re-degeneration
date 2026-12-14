import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.program.model.listing.Function;
import ghidra.program.model.address.AddressSet;
import java.math.BigInteger;
import java.io.*;
import java.util.ArrayList;
public class DecompileHud extends GhidraScript {
 public void run() throws Exception {
  var first=toAddr("81007400");var last=toAddr("8100ac00");
  var manager=currentProgram.getFunctionManager();var iter=manager.getFunctions(new AddressSet(first,last),true);var starts=new ArrayList<ghidra.program.model.address.Address>();while(iter.hasNext()) starts.add(iter.next().getEntryPoint());for(var a:starts)manager.removeFunction(a);
  currentProgram.getListing().clearCodeUnits(first,last,false);
  var tmode=currentProgram.getProgramContext().getRegister("TMode");currentProgram.getProgramContext().setValue(tmode,first,last,BigInteger.ONE);
  for(int i=1;i<getScriptArgs().length;i++){var a=toAddr(getScriptArgs()[i]);disassemble(a);if(getFunctionAt(a)==null)createFunction(a,null);}
  DecompInterface d=new DecompInterface(); d.openProgram(currentProgram);
  try(PrintWriter w=new PrintWriter(getScriptArgs()[0])){
   for(int i=1;i<getScriptArgs().length;i++){
    String a=getScriptArgs()[i]; Function f=getFunctionAt(toAddr(a));if(f==null){w.println("MISSING "+a);continue;}
    w.println("ADDRESS "+a+" "+f.getName());var r=d.decompileFunction(f,45,monitor);w.println(r.decompileCompleted()?r.getDecompiledFunction().getC():r.getErrorMessage());
   }
  }finally{d.dispose();}
 }
}

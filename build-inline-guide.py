from pathlib import Path
import ast,json,shutil
root=Path.cwd();dest=root/'site/guide-images';dest.mkdir(exist_ok=True)
result={}
for lang,name in [('en','make_guide_en.py'),('ru','make_guide.py')]:
 pages=[];page=None
 for node in ast.parse((root/'guide-tools'/name).read_text()).body:
  if not isinstance(node,ast.Expr) or not isinstance(node.value,ast.Call):continue
  call=node.value
  if not isinstance(call.func,ast.Name):continue
  kind=call.func.id
  if kind not in ['section','text','heading','table','note','screenshot']:continue
  try:args=[ast.literal_eval(x) for x in call.args[:(3 if kind=='screenshot' else 2 if kind=='section' else 1)]]
  except (ValueError,TypeError):continue
  if kind=='section':
   page={'title':args[0],'label':args[1],'blocks':[]};pages.append(page);continue
  if not page:continue
  block={'type':kind,'args':args}
  if kind=='table':
   for kw in call.keywords:
    if kw.arg=='headers':block['headers']=ast.literal_eval(kw.value)
  if kind=='screenshot':shutil.copy2(root/'qa/screens'/(args[0]+'.png'),dest/(args[0]+'.png'))
  page['blocks'].append(block)
 assert len(pages)==13,(lang,len(pages))
 result[lang]=pages
(root/'site/guide-content.json').write_text(json.dumps(result,ensure_ascii=False,indent=2).replace('r45','1.0'))
print('Guide:',{k:len(v) for k,v in result.items()})

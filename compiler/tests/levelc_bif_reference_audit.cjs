'use strict';

const fs = require('node:fs');
const path = require('node:path');
const {args,exercise} = require('./contract_fixture.cjs');
const source = path.join(__dirname,'rexx_src','levelc_bif_reference_audit.rexx');
const expected = source.replace(/\.rexx$/,'.expected');
const read = file => fs.readFileSync(file,'utf8').replaceAll('\r\n','\n');
exercise(args(),[__filename,source,expected],fixture=>{
    fixture.case('reference_audit',read(source),read(expected),{strict:true});
});
console.log('PASS Level C BIF reference audit');

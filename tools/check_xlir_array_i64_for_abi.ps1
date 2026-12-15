param(
    [string]$Root = "",
    [string]$OutputDirectory = ""
)

$ErrorActionPreference = "Stop"

if ( $Root -eq "" ) {
    $Root = Split-Path -Parent $PSScriptRoot
}

$xl = Join-Path $Root "release\win_x64\xl.exe"
$source = Join-Path $Root "test\cases\xlir_array_i64_for_abi.xl"
$privateSource = Join-Path $Root "test\cases\cgen_xlir_array_i64_private_snapshot.xl"
$rejectSource = Join-Path $Root "test\cases\cgen_xlir_array_i64_for_escape_reject.xl"
$compatSource = Join-Path $Root "test\cases\cgen_export_typed_container_abi.xl"
$hostSource = Join-Path $Root "test\cases\xlir_array_i64_for_snapshot_host.c"
$outputDir = if ($OutputDirectory) { [System.IO.Path]::GetFullPath($OutputDirectory) } else { Join-Path $Root "build\test" }
$typedJsonPath = Join-Path $outputDir "xlir_array_i64_for_abi.typed.json"
$loweredJsonPath = Join-Path $outputDir "xlir_array_i64_for_abi.lowered.json"
$rejectTypedJsonPath = Join-Path $outputDir "xlir_array_i64_for_escape_reject.typed.json"
$rejectCPath = Join-Path $outputDir "xlir_array_i64_for_escape_reject.c"
$cPath = Join-Path $outputDir "xlir_array_i64_for_abi_generated.c"
$privateCPath = Join-Path $outputDir "xlir_array_i64_private_snapshot.c"
$compatCPath = Join-Path $outputDir "cgen_export_typed_container_abi_xlir.c"

foreach ( $path in @($xl, $source, $privateSource, $rejectSource, $compatSource, $hostSource) ) {
    if ( ! (Test-Path -LiteralPath $path -PathType Leaf) ) {
        throw "XLIR array<i64> for ABI gate input is missing: $path"
    }
}
if ($OutputDirectory -and (Test-Path -LiteralPath $outputDir)) { throw 'Require a fresh Array gate output directory' }
New-Item -ItemType Directory -Force -Path $outputDir | Out-Null

& $xl ir $source --typed --format json --emit $typedJsonPath
if ( $LASTEXITCODE -ne 0 ) { throw "XLIR array<i64> for typed JSON failed" }
$typed = [System.IO.File]::ReadAllText(
    $typedJsonPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$arrayLoops = @($typed.nodes | Where-Object {
    $_.loopAbiName -like "xvalue-array-i64-*"
})
if ( $arrayLoops.Count -ne 12 -or
     @($arrayLoops | Where-Object {
         $_.loopAbiName -eq "xvalue-array-i64-value" -and
         $_.loopErrorAbiName -eq "no-raise"
     }).Count -ne 10 -or
     @($arrayLoops | Where-Object {
         $_.loopAbiName -eq "xvalue-array-i64-index-value" -and
         $_.loopErrorAbiName -eq "no-raise"
     }).Count -ne 2 ) {
    throw "Typed XLIR array<i64> loop target layout or error effect is not exact"
}
$i64Types = @($typed.types | Where-Object { $_.cAbi -eq 3 })
$arrayTypes = @($typed.types | Where-Object {
    $_.kind -eq 6 -and $_.collectionAbiName -eq "array" -and
    $_.cAbi -eq 26 -and $_.ownershipAbi -eq 2 -and
    @($_.params).Count -eq 1 -and $_.params[0] -eq $i64Types[0].id
})
if ( $arrayTypes.Count -ne 1 -or $i64Types.Count -ne 1 ) {
    throw "Typed XLIR array loop is not tied to the exact managed array<i64> ABI"
}
if ( @($arrayLoops | Where-Object {
        $_.loopResourceAbiName -notin @(
            "xvalue-shallow-snapshot-release",
            "xvalue-owned-iterator-release") -or
        $_.loopResourceType -ne $arrayTypes[0].id
    }).Count -ne 0 -or
     @($arrayLoops | Where-Object {
        $_.loopResourceAbiName -eq "xvalue-shallow-snapshot-release"
    }).Count -ne 10 -or
     @($arrayLoops | Where-Object {
        $_.loopResourceAbiName -eq "xvalue-owned-iterator-release"
    }).Count -ne 2 ) {
    throw "Typed XLIR array loop does not carry its exact snapshot resource ABI"
}

& $xl ir $source --lowered --format json --emit $loweredJsonPath
if ( $LASTEXITCODE -ne 0 ) { throw "XLIR array<i64> for lowered JSON failed" }
$lowered = [System.IO.File]::ReadAllText(
    $loweredJsonPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$loopIds = @($arrayLoops | ForEach-Object { $_.id })
$loopInstructions = @($lowered.instructions | Where-Object {
    $_.origin -in $loopIds
})
$instructionBlock = @{}
$instructionIndex = @{}
foreach ( $block in @($lowered.blocks) ) {
    for ( $index = [long]$block.firstInstruction;
          $index -lt [long]$block.firstInstruction + [long]$block.instructionCount;
          ++$index ) {
        $instruction = $lowered.instructions[$index]
        $instructionBlock[[string]$instruction.id] = [long]$block.id
        $instructionIndex[[string]$instruction.id] = $index
    }
}
$snapshotReleaseCounts = @()
$transactionSuccessors = @()
$transactionFailureSuccessors = @()
$errorUnwindSuccessors = @()
foreach ( $loopId in $loopIds ) {
    $typedLoop = @($arrayLoops | Where-Object { $_.id -eq $loopId })[0]
    $instructions = @($loopInstructions | Where-Object { $_.origin -eq $loopId })
    $clones = @($instructions | Where-Object {
        $_.kindName -eq "runtime-call" -and
        $_.runtimeOpName -eq "xvalue-clone" -and $_.operandCount -eq 1
    })
    $counts = @($instructions | Where-Object {
        $_.kindName -eq "runtime-call" -and
        $_.runtimeOpName -eq "xvalue-count" -and $_.operandCount -eq 1
    })
    $items = @($instructions | Where-Object {
        $_.kindName -eq "runtime-call" -and
        $_.runtimeOpName -eq "xvalue-array-at-i64-integer" -and
        $_.operandCount -eq 2
    })
    $expectedCloneCount = if ( $typedLoop.loopResourceAbiName -eq
        "xvalue-shallow-snapshot-release" ) { 1 } else { 0 }
    if ( $clones.Count -ne $expectedCloneCount -or
         $counts.Count -ne 1 -or $items.Count -ne 1 ) {
        throw "Lowered XLIR array loop does not match its clone-or-transfer/count/typed-item contract: n$loopId"
    }
    $owners = @($lowered.loopOwners | Where-Object {
        $_.origin -eq $loopId -and $_.target -eq 0 -and $_.type -eq $arrayTypes[0].id
    })
    if ($owners.Count -ne 1) { throw "Array loop has no unique hidden owner: n$loopId" }
    $snapshotStores = @($instructions | Where-Object {
        $_.kindName -eq "store" -and $_.type -eq $arrayTypes[0].id -and
        $_.operandCount -eq 1 -and $_.targetSymbol -eq $owners[0].symbol
    })
    if ( $snapshotStores.Count -ne 1 -or $snapshotStores[0].id -le $counts[0].id -or
         $snapshotStores[0].operands[0] -ne $counts[0].operands[0] ) {
        throw "Lowered XLIR array loop acquisition is not owned by compiler resource storage: n$loopId"
    }
    $protected = @($instructions | Where-Object { $_.result -eq $counts[0].operands[0] })
    if ($protected.Count -ne 1 -or $protected[0].kindName -ne 'load' -or
        $protected[0].targetSymbol -eq $owners[0].symbol) {
        throw "Array setup must protect its snapshot before checked count: n$loopId"
    }
    $acquisition = @($instructions | Where-Object {
        $_.kindName -eq 'store' -and $_.targetSymbol -eq $protected[0].targetSymbol -and
        $_.type -eq $arrayTypes[0].id -and $_.operandCount -eq 1 -and $_.id -lt $protected[0].id
    })
    if ($acquisition.Count -ne 1 -or ($expectedCloneCount -eq 1 -and
        $acquisition[0].operands[0] -ne $clones[0].result)) {
        throw "Array evaluation owner does not acquire the exact clone/temporary: n$loopId"
    }
    if ($lowered.instructions[[int]$counts[0].index+1].kindName -ne 'error-test' -or
        $lowered.instructions[[int]$items[0].index+1].kindName -ne 'error-test') {
        throw "Array count/item read must expose physical failure edges: n$loopId"
    }
    $snapshotSymbol = $snapshotStores[0].targetSymbol
    $itemFailure = @($lowered.blocks | Where-Object {
        $_.id -eq $lowered.instructions[[int]$items[0].index+1].falseTarget
    })
    if ($itemFailure.Count -ne 1) { throw "Array item failure has no exact CFG target: n$loopId" }
    $itemFailureInstructions = @($lowered.instructions | Select-Object -Skip ([int]$itemFailure[0].firstInstruction) |
        Select-Object -First ([int]$itemFailure[0].instructionCount))
    if (@($itemFailureInstructions | Where-Object {
        $_.kindName -eq 'release' -and $_.targetSymbol -eq $snapshotSymbol
    }).Count -ne 1) { throw "Array item failure must close its activated snapshot exactly once: n$loopId" }
    $releases = @($instructions | Where-Object {
        $_.kindName -eq "release" -and $_.type -eq $arrayTypes[0].id -and
        $_.targetSymbol -eq $snapshotSymbol -and $_.operandCount -eq 0
    })
    $loopBranch = @($instructions | Where-Object {
        $_.kindName -eq "branch" -and $_.falseTarget -ne 0
    })
    if ( $loopBranch.Count -ne 1 ) {
        throw "Lowered XLIR array loop has no unique condition branch: n$loopId"
    }
    $exitBlock = [long]$loopBranch[0].falseTarget
    $canonicalReleases = @($releases | Where-Object {
        $instructionBlock[[string]$_.id] -eq $exitBlock
    })
    if ( $canonicalReleases.Count -ne 1 -or $releases.Count -lt 1 ) {
        throw "Lowered XLIR array loop has no unique canonical exit release: n$loopId"
    }
    foreach ( $release in $releases ) {
        $releaseBlock = $instructionBlock[[string]$release.id]
        $block = @($lowered.blocks | Where-Object { $_.id -eq $releaseBlock })
        if ( $block.Count -ne 1 ) {
            throw "Lowered XLIR array loop release does not belong to one block: n$loopId"
        }
        $blockInstructions = @($lowered.instructions |
            Select-Object -Skip ([int]$block[0].firstInstruction) |
            Select-Object -First ([int]$block[0].instructionCount))
        $releaseOffset = [int]$instructionIndex[[string]$release.id] -
            [int]$block[0].firstInstruction
        $terminal = $blockInstructions[-1]
        if ( $terminal.kindName -eq "error-test" ) {
            $beginOffset = -1
            for ( $offset = 0; $offset -lt $releaseOffset; ++$offset ) {
                if ( $blockInstructions[$offset].kindName -eq "cleanup-begin" ) {
                    $beginOffset = $offset
                }
            }
            $captureOffset = $releaseOffset + 1
            while ( $captureOffset -lt $blockInstructions.Count -and
                    $blockInstructions[$captureOffset].kindName -eq "release" ) {
                ++$captureOffset
            }
            if ( $beginOffset -lt 0 -or $captureOffset + 2 -ne $blockInstructions.Count - 1 -or
                 $blockInstructions[$captureOffset].kindName -ne "cleanup-capture" -or
                 $blockInstructions[$captureOffset + 1].kindName -ne "cleanup-end" -or
                 $terminal.trueTarget -eq 0 -or $terminal.falseTarget -eq 0 ) {
                throw "Lowered XLIR array loop release is not enclosed by one complete cleanup transaction: n$loopId"
            }
            for ( $offset = $beginOffset + 1; $offset -lt $captureOffset; ++$offset ) {
                if ( $blockInstructions[$offset].kindName -ne "release" ) {
                    throw "Lowered XLIR array loop cleanup transaction contains a non-release action: n$loopId"
                }
            }
            $successBlock = @($lowered.blocks | Where-Object { $_.id -eq $terminal.trueTarget })
            $failureBlock = @($lowered.blocks | Where-Object { $_.id -eq $terminal.falseTarget })
            if ( $successBlock.Count -ne 1 -or $failureBlock.Count -ne 1 ) {
                throw "Lowered XLIR array loop cleanup transaction has an unresolved CFG successor: n$loopId"
            }
            $successTerminal = $lowered.instructions[
                [int]$successBlock[0].firstInstruction + [int]$successBlock[0].instructionCount - 1]
            $failureTerminal = $lowered.instructions[
                [int]$failureBlock[0].firstInstruction + [int]$failureBlock[0].instructionCount - 1]
            if ( $successTerminal.kindName -notin @("return", "throw", "jump") -or
                 $failureTerminal.kindName -notin @("return", "throw", "jump") ) {
                throw "Lowered XLIR array loop cleanup transaction does not rejoin an explicit CFG transfer: n$loopId"
            }
            $transactionSuccessors += $successTerminal.kindName
            $transactionFailureSuccessors += $failureTerminal.kindName
        }
        elseif ( $terminal.kindName -in @("return", "throw", "jump") ) {
            if ( $blockInstructions.Count -lt 4 -or
                 $blockInstructions[$blockInstructions.Count - 2].kindName -ne "error-unwind-end" ) {
                throw "Lowered XLIR array loop release does not terminate a complete error unwind: n$loopId"
            }
            $endOffset = $blockInstructions.Count - 2
            $beginOffset = -1
            for ( $offset = 0; $offset -lt $releaseOffset; ++$offset ) {
                if ( $blockInstructions[$offset].kindName -eq "error-unwind-begin" ) {
                    $beginOffset = $offset
                }
            }
            if ( $beginOffset -lt 0 ) {
                throw "Lowered XLIR array loop error release has no unwind begin marker: n$loopId"
            }
            for ( $offset = $beginOffset + 1; $offset -lt $endOffset; ++$offset ) {
                if ( $blockInstructions[$offset].kindName -ne "release" ) {
                    throw "Lowered XLIR array loop error unwind contains a non-release action: n$loopId"
                }
            }
            $errorUnwindSuccessors += $terminal.kindName
        }
        else {
            throw "Lowered XLIR array loop release has no verified cleanup/unwind protocol: n$loopId"
        }
    }
    $snapshotReleaseCounts += $releases.Count
}
if ( @($snapshotReleaseCounts | Where-Object { $_ -lt 1 }).Count -ne 0 -or
     @($transactionSuccessors | Where-Object { $_ -eq "return" }).Count -ne 2 -or
     @($transactionFailureSuccessors | Where-Object { $_ -eq "throw" }).Count -lt 1 -or
     @($transactionFailureSuccessors | Where-Object { $_ -eq "jump" }).Count -lt 1 -or
     @($errorUnwindSuccessors | Where-Object { $_ -eq "throw" }).Count -lt 1 -or
     # Two outer catches each have a body-call failure and an item-read failure.
     @($errorUnwindSuccessors | Where-Object { $_ -eq "jump" }).Count -ne 4 ) {
    throw "Lowered XLIR array-loop resource exits do not cover return, exception and finally routes exactly"
}

& $xl ir $rejectSource --typed --format json --emit $rejectTypedJsonPath
if ( $LASTEXITCODE -ne 0 ) { throw "XLIR dynamic non-container typed JSON failed" }
$rejectedTyped = [System.IO.File]::ReadAllText(
    $rejectTypedJsonPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$rejectedLoops = @($rejectedTyped.nodes | Where-Object { $_.kind -eq 19 })
if ( $rejectedLoops.Count -ne 1 -or @($rejectedLoops | Where-Object {
        $_.loopAbiName -ne "xvalue-iterator-value" -or
        $_.loopKeyAbiName -ne "none" -or
        $_.loopItemAbiName -ne "dynamic-logical-xvalue" -or
        $_.loopErrorAbiName -ne "may-raise" -or
        $_.loopResourceAbiName -ne "xvalue-iterator-destroy" -or
        $_.loopResourceType -le 0
    }).Count -ne 0 ) {
    throw "Typed XLIR did not exclude dynamic var from the static array ABI"
}
& $xl cgen $rejectSource --backend xlir --emit $rejectCPath
if ( $LASTEXITCODE -ne 0 ) {
    throw "XLIR dynamic non-container checked iterator Cgen failed"
}
$dynamicGenerated = [System.IO.File]::ReadAllText(
    $rejectCPath, [System.Text.Encoding]::UTF8)
# Dynamic iteration reports the diagnostic in the shared runtime. Verify the
# checked call in generated C and exercise the actual failing edge as well.
$dynamicCreate = '(v\d+) = xl6CollectionValueIteratorCreateV1\(v\d+\);\s*if \(\1 != NULL\) goto b\d+; else goto b\d+;'
if ( ([regex]::Matches($dynamicGenerated, $dynamicCreate)).Count -ne 1 -or
     $dynamicGenerated.Contains("xl6ArrayReadI64V1") ) {
    throw "XLIR non-container source was not routed exclusively to the checked dynamic TypeError ABI"
}
$rejectLog = Join-Path $outputDir "xlir_array_i64_for_escape_reject.log"
& $xl run $rejectSource --backend xlir *> $rejectLog
if ( $LASTEXITCODE -ne 1 -or
     !(Select-String -LiteralPath $rejectLog -SimpleMatch 'TypeError: for in value must be array, list, set or dict' -Quiet) ) {
    throw "XLIR non-container iteration must fail with the dynamic TypeError"
}

& $xl cgen $source --backend xlir --emit $cPath
if ( $LASTEXITCODE -ne 0 ) { throw "XLIR array<i64> for Cgen failed" }
$generated = [System.IO.File]::ReadAllText($cPath, [System.Text.Encoding]::UTF8)
# Only the two-element literal in the module body uses stack storage.
# Its count, indexed read and exit are matched against the IR below.
$stack = [regex]::Matches($generated, 'int64_t (stack_array_(\d+))\[2\];')
if ($stack.Count -ne 1 -or [regex]::Matches($generated, '\bstack_array_\d+\[').Count -ne 4) {
    throw 'Expected one stack declaration, two initializers and one indexed read'
}
$stackName = $stack[0].Groups[1].Value
$stackCreate = $stack[0].Groups[2].Value
$literal = @($lowered.instructions | Where-Object { $_.result -eq $stackCreate -and $_.runtimeOpName -eq 'array-create' })
if ($literal.Count -ne 1 -or !$generated.Contains("$stackName[0]=") -or !$generated.Contains("$stackName[1]=")) {
    throw 'The stack literal must have an array producer and initialize both elements'
}
if ( ([regex]::Matches($generated, "=\s*xl6ValueCloneV1\(v\d+\);")).Count -ne 10 -or
     ([regex]::Matches($generated, "=\s*xl6CollectionCountV1\(v\d+\);")).Count -ne 11 -or
     ([regex]::Matches($generated,
        "=\s*xl6ArrayReadI64V1\(v\d+, 0x[0-9A-F]+ULL, 0x[0-9A-F]+ULL, v\d+\);")).Count -ne 12 -or
     ([regex]::Matches($generated,
        "extern const int64_t\* xl6ArrayPrivateI64DataV1\(const xvalue\*,uint64_t,uint64_t,size_t\*\);")).Count -ne 2 -or
     ([regex]::Matches($generated, "array_items=xl6ArrayPrivateI64DataV1\(")).Count -ne 2 -or
     ([regex]::Matches($generated, 'xlir_jump_if_leaf_cleanup_pending\(array_first_\d+\);\s*v\d+=array_items\[')).Count -ne 1 -or
     ([regex]::Matches($generated, 'xlir_jump_if_leaf_cleanup_pending\(array_first_(\d+)\);\s*xlir_array_step\((s\d+)\);\s*array_odd_\1:;\s*xlir_jump_if_leaf_cleanup_pending\(array_second_\1\);\s*xlir_array_step\(\2\+1\);')).Count -ne 1 -or
     ([regex]::Matches($generated, 'array_second_(\d+):;\s*\+\+s\d+;\s*array_first_\1:;')).Count -ne 1 -or
     ([regex]::Matches($generated, 'array_first_\d+:;\s*array_retry_(\d+)=true; goto b\1;')).Count -ne 2 -or
     ([regex]::Matches($generated, "if \(array_retry_\d+\) goto b\d+;")).Count -ne 2 -or
     ([regex]::Matches($generated, "array_retry_\d+=false;")).Count -ne 2 -or
     ([regex]::Matches($generated, "\bfor\s*\(")).Count -ne 0 -or
     $generated.Contains("loopAbi") ) {
    throw "XLIR array<i64> loop C rendering is not mechanical from verified CFG"
}
$renderedBlocks = @{}
$stackLoops = 0
foreach ($label in [regex]::Matches($generated, '(?ms)^b(\d+):;\s*(.*?)(?=^b\d+:;|^\}|\z)')) {
    $renderedBlocks[$label.Groups[1].Value] = $label.Groups[2].Value
}
foreach ( $loopId in $loopIds ) {
    $clone = @($loopInstructions | Where-Object {
        $_.origin -eq $loopId -and $_.runtimeOpName -eq "xvalue-clone"
    })
    $owner = @($lowered.loopOwners | Where-Object { $_.origin -eq $loopId -and $_.target -eq 0 })[0]
    $snapshotStore = @($loopInstructions | Where-Object {
        $_.origin -eq $loopId -and $_.kindName -eq "store" -and
        $_.type -eq $arrayTypes[0].id -and $_.operandCount -eq 1 -and
        $_.targetSymbol -eq $owner.symbol
    })[0]
    $releases = @($loopInstructions | Where-Object {
        $_.origin -eq $loopId -and $_.kindName -eq "release" -and
        $_.targetSymbol -eq $snapshotStore.targetSymbol
    })
    $symbol = $snapshotStore.targetSymbol
    $item = @($loopInstructions | Where-Object {
        $_.origin -eq $loopId -and $_.runtimeOpName -eq 'xvalue-array-at-i64-integer'
    })[0]
    if ($generated.Contains("v$($item.result)=$stackName[(size_t)v$($item.operands[1])];")) {
        $stackLoops++
        $length = @($loopInstructions | Where-Object {
            $_.origin -eq $loopId -and $_.runtimeOpName -eq 'xvalue-count'
        })[0]
        $branch = @($loopInstructions | Where-Object { $_.origin -eq $loopId -and $_.kindName -eq 'branch' })[0]
        $exit = $renderedBlocks[[string]$branch.falseTarget]
        if ($clone.Count -ne 0 -or !$generated.Contains("v$($length.result)=2;") -or
            $generated -match "\bs$symbol\b" -or !$exit -or
            $exit -notmatch 'xlir_jump_if_leaf_cleanup_empty\(b(\d+)\);\s*if \(xl6ErrorScopeCompleteLeafCleanupV1\(\)\) goto b\1; else goto b\d+;') {
            throw 'The direct literal requires a fixed count, no heap owner and a checked exit'
        }
        continue
    }
    $renderedReleasePattern =
        [regex]::Escape("xvalue* const xlir_empty = {0};") +
        "\s*" + [regex]::Escape("{ const XL6_SlotWrite xlir_writes[] = {") + "\s*" +
        [regex]::Escape("{ &(xlir_released), &(s$symbol), sizeof(xlir_released) },") +
        "\s*" +
        [regex]::Escape("{ &(s$symbol), &(xlir_empty), sizeof(s$symbol) },") +
        "\s*" + [regex]::Escape("}; (xl6SlotRuntimeV1Get()->Apply)(xlir_writes, sizeof(xlir_writes)/sizeof(*xlir_writes)); }") +
        "\s*" + [regex]::Escape("xrtValueRelease(xlir_released);")
    $directReleasePattern = [regex]::Escape("{ xvalue* detached = s$symbol; s$symbol = NULL; xrtValueRelease(detached); }")
    # A THROW can forward to an earlier identical unwind. Require one
    # detach per logical exit and no additional physical release sites.
    $sites = @{}
    foreach ($release in $releases) {
        $id = [string]$instructionBlock[[string]$release.id]
        $body = $renderedBlocks[$id]
        $block = $lowered.blocks[[int]$id - 1]
        $terminal = $lowered.instructions[$block.firstInstruction + $block.instructionCount - 1]
        if ($terminal.kindName -eq 'throw' -and $release.errorScope -gt 0 -and
            $lowered.instructions[$release.errorScope - 1].kindName -eq 'error-unwind-begin' -and
            $body -match '(?m)^ *goto b(\d+);\s*\z') {
            $id = $Matches[1]
            $body = $renderedBlocks[$id]
            if ($body -notmatch '^\{ xerror\* original = xrtTakeError\(\);' -or
                $body -notmatch 'return \(xlir_result_\w+\)\{ false \};\s*\z') {
                throw "Array-loop exit did not forward to a terminal unwind: n$loopId"
            }
        }
        if (!$body -or [regex]::Matches($body, "$renderedReleasePattern|$directReleasePattern").Count -ne 1) {
            throw "Missing or duplicated array-loop release for s$symbol in b$id"
        }
        $sites[$id] = $true
    }
    $renderedReleaseCount = ([regex]::Matches($generated, $renderedReleasePattern)).Count +
        ([regex]::Matches($generated, $directReleasePattern)).Count
    if ( $renderedReleaseCount -ne $sites.Count -or
         $generated.Contains("xrtValueRelease(s$symbol);") ) {
        throw "Generated C does not mechanically preserve every array-loop resource exit: n$loopId"
    }
}

if ($stackLoops -ne 1) { throw 'Exactly one owned literal loop must use the verified stack read' }
& $xl cgen $compatSource --backend xlir --emit $compatCPath
if ( $LASTEXITCODE -ne 0 ) {
    throw "XLIR established exported array<int> parameter loop compatibility Cgen failed"
}

& $xl cgen $privateSource --backend xlir --emit $privateCPath
if ( $LASTEXITCODE -ne 0 ) { throw 'Private integer array snapshot Cgen failed' }
$privateGenerated = [System.IO.File]::ReadAllText($privateCPath, [System.Text.Encoding]::UTF8)
# All three producers have unit-step scalar range bodies. Their consumers
# differ in whether an alias or mutation requires a snapshot.
if ( ([regex]::Matches($privateGenerated, 'while \(write_tail\.pos<write_tail\.end\) \{')).Count -ne 3 -or
     ([regex]::Matches($privateGenerated, 'xlir_jump_if_leaf_cleanup_empty\(write_more_\d+\);')).Count -ne 3 ) {
    throw 'Scalar append loops must check deferred cleanup after each reserved slot'
}
if ( ([regex]::Matches($privateGenerated, "v\d+ = xrtValueRetain\(v\d+\);")).Count -ne 0 -or
     ([regex]::Matches($privateGenerated, "v\d+=xrtTypedArrayCreate\(xrtTypeInt64\(\)\);")).Count -ne 1 -or
     ([regex]::Matches($privateGenerated, "array_items=\(const int64_t\*\)xrtTypedArrayConstData\(s\d+\);")).Count -ne 1 -or
     ([regex]::Matches($privateGenerated, "v\d+ = xl6ValueCloneV1\(v\d+\);")).Count -ne 2 -or
     ([regex]::Matches($privateGenerated, "array_items=xl6ArrayPrivateI64DataV1\(")).Count -ne 1 ) {
    throw 'Only the private scalar traversal may use local typed storage. Publication and mutation require snapshots'
}
# sum_appended borrows the snapshot. Its one typed owner needs one normal
# destroy and one shared exceptional destroy, independent of the view.
$destroy = '\{ xtypedarray\* detached=(s\d+); \1=NULL; if \(detached\) xrtTypedArrayDestroy\(detached\); \}'
$drops = [regex]::Matches($privateGenerated, $destroy)
if ($drops.Count -ne 2 -or $drops[0].Groups[1].Value -ne $drops[1].Groups[1].Value -or
    [regex]::Matches($privateGenerated, "xrtSetErrorTake\(original\); xl6ErrorScopeCaptureFailure\(&xlir_unwind\); \}\s*$destroy").Count -ne 1 -or
    [regex]::Matches($privateGenerated, "xl6ErrorScopeBegin\(&xlir_unwind\)\) abort\(\);\s*$destroy").Count -ne 1) {
    throw 'Borrowed snapshots must share the owner unwind and preserve the separate normal release'
}
& $xl run $privateSource --backend xlir
if ( $LASTEXITCODE -ne 0 ) { throw 'Private integer array snapshot runtime checks failed' }

# TinyCC tests the imported queue head in assembly, bypassing the GCC
# host's atomic-load hook. Schedule work immediately before the real poll.
$foldDir = Join-Path $outputDir ("array-fold-jit-" + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $foldDir | Out-Null
$cases = Join-Path $Root 'test/cases'
$foldC = Join-Path $foldDir 'cgen_xlir_array_index_loop.c'
& $xl cgen (Join-Path $cases 'cgen_xlir_array_index_loop.xl') --backend xlir --emit $foldC
if ($LASTEXITCODE) { throw 'Array fold JIT fixture Cgen failed' }
$foldText = [IO.File]::ReadAllText($foldC)
$poll = 'xlir_jump_if_leaf_cleanup_pending(array_'
if (!$foldText.Contains($poll)) { throw 'Array fold JIT fixture has no inline cleanup polls' }
[IO.File]::WriteAllText($foldC, $foldText.Replace($poll, "poll(); $poll"), [Text.UTF8Encoding]::new($false))
$foldHost = Join-Path $foldDir 'fold_host.c'
@'
#define XL6_TCC_JIT_DATA_IMPORTS 1
#define main index_full_main
#include "cgen_xlir_array_index_loop_host.c"
#undef main
#if defined(NDEBUG) || !defined(xlir_leaf_cleanup_head)
#error Need checked TCC polls
#endif
int main(void) {
    checkFolds();
    assert(!xrtGetError());
    puts("JIT array fold cleanup passed");
    return 0;
}
'@ | Set-Content -LiteralPath $foldHost -Encoding ascii
& $xl run $foldHost --inc-path $foldDir --inc-path $cases
if ($LASTEXITCODE) { throw 'JIT array fold lost a cleanup, element or error on resumption' }

# The host counts actual scope bindings and relocates the backing array
# between scalar accesses. Keep source locations on the capacity error.
$leafC = Join-Path $foldDir 'cgen_xlir_array_leaf.c'
& $xl cgen (Join-Path $cases 'cgen_xlir_array_leaf.xl') --backend xlir --emit $leafC
if ($LASTEXITCODE) { throw 'Private array scalar access Cgen failed' }
$leafText = [IO.File]::ReadAllText($leafC)
if ([regex]::Matches($leafText, 'static inline bool xlir_array_access_end\(').Count -ne 1 -or
    [regex]::Matches($leafText, 'xlir_array_access_end\(bound,valid,').Count -ne 5) {
    throw 'Expected one shared error path for set, length, read, loop count and capacity'
}
& $xl run (Join-Path $cases 'cgen_xlir_array_leaf_host.c') --inc-path $foldDir
if ($LASTEXITCODE) { throw 'Private array access lost a cleanup, diagnostic or storage update' }

$stackC = Join-Path $foldDir 'cgen_xlir_stack_array_cleanup.c'
& $xl cgen (Join-Path $cases 'cgen_xlir_stack_array_cleanup.xl') --backend xlir --emit $stackC
if ($LASTEXITCODE) { throw 'Stack array cleanup Cgen failed' }
$stackText = [IO.File]::ReadAllText($stackC)
if ([regex]::Matches($stackText, 'int64_t stack_array_\d+\[2\];').Count -ne 3 -or
    [regex]::Matches($stackText, 'if \(!xlir_complete_leaf_cleanup\(\)\) goto b\d+;').Count -ne 2 -or
    $stackText.Contains('xl6ArrayReadI64V1(') -or $stackText.Contains('xl6CollectionCountV1(')) {
    throw 'Expected three stack loops with two fused bodies and no heap array reads'
}
& $xl run (Join-Path $cases 'cgen_xlir_stack_array_cleanup_host.c') --inc-path $foldDir
if ($LASTEXITCODE) { throw 'Stack array count or item cleanup observed the wrong prefix' }

$continuationOutput = Join-Path $outputDir ("array-language-lifetimes-" + [Guid]::NewGuid().ToString('N'))
& python (Join-Path $Root 'tools\check_stdlib_collection_continuations.py') --array-only --out $continuationOutput
if ($LASTEXITCODE -ne 0) { throw 'Array language lifetime O0/O2 gate failed' }

Write-Output "XLIR array<i64> for ABI gate ok: exact named and owned-rvalue admission, first-class shallow-snapshot and owned-iterator LoopResourceAbi, clone-or-transfer acquisition, count/index CFG, typed i64 projection, call/return admission, local and outward exception routing, return/throw/finally cleanup, continue/break canonical release, non-container excluded from array ABI and routed to checked dynamic TypeError, mechanical C, strict compile, and runtime snapshot/transfer semantics."
exit 0

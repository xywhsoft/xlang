"""Compare model and session calls with handwritten C in one installed image."""

from check_xhttp_server_bench import measure_installed, run_cli
from check_xllm import check_installed
from check_xllm_host import BINDINGS, PRODUCTS


# Keep the enum, display text, reusable output and owned-copy cases together.
SESSION_CORE = (
    "state", "safety", "output", "configOwner", "budgetOwner", "statsOwner",
    "createSession", "createNamed", "invalidWindow", "copyConfig", "copyNamed",
    "copyStyle", "readStyle", "fillBudget", "readBudget", "fillStats", "readSession",
    "profileInit", "profileOpen", "profileApply", "turnReset", "textReset",
    "messageReset", "callReset", "copyOwned",
)


WORKLOADS = {"xllm": ("text", "long", "error", "domain", "stage", "finish", "part", "message", "tool",
                       "estimate", "write", "copy", "bytes", "append", "file", "json", "role",
                       "request", "times", "options", "model", "textMessage", "messageClone", "toolSchema",
                       "choice", "toolName", "toolResult",
                       "profile", "modelError", "lookup", "supports", "validate", "validateRequest",
                       "validateDetailed", "rejectRequest", "errorText", "errorCode", "retryable",
                       "identity", "resetError", "readCause", "builtinName",
                       "config", "invalidClient", "snapshot", "noProfile", "setProfile", "body", "bodyAlias", "bodyError",
                       "deadline", "emptyResponse", "responseView", "responseContent", "responseBlock",
                       "responseStats", "responseMessage", "responseAlias",
                       "historyOpen", "historyText", "historyMessage", "historyTool", "historyCount",
                       "historyMissing", "historyRole", "historyContent", "historyData", "historyAppend",
                       "historyResponse", "historyTextReady", "historyToolReady",
                       "setCancel", "cancelled", "futureDone", "waitAgain", "cancelAgain", "startRejected",
                       "moveMessage", "moveTools", "copy4k", "borrow4k", "replaceTools", "clearTools",
                       "copyNine", "borrowNine", "borrowBoth",
                       "hookRequestSet", "hookClientSet", "hookSix", "hookCloneReject", "hookWireReject", "hookProbeReject",
                       "hookReply", "hookWait", "hookDrop", "hookChange", "hookDefault", "hookReplace",
                       "eventEmpty", "eventLength", "eventText", "eventUsage", "eventTools",
                       "eventWait", "eventCancel", "eventFinalCancel", "eventClose"),
             "xllm-trust": ("trustedClient", "invalidTrusted"),
             "xllm-engine": ("sharedEngine", "invalidShared"),
             "xllm-future": ("futureDone", "keepFuture", "waitFuture", "futureState"),
             "xllm-lifetime": ("openClient", "openBuiltin", "complete", "startWait"),
             "xllm-session-core": SESSION_CORE,
             "xllm-session": (*SESSION_CORE,
                              "entrySequence", "entryText", "missingEntry", "entryArgument", "promptText",
                              "promptRepeat", "readPath", "dedupPath", "tailRole", "noSummary",
                              "pendingCount", "pendingName", "usageUpdate", "branchFull", "branchPrefix",
                              "branchInvalid", "rewind", "render", "referenceReset", "textToolReset",
                              "imageToolReset", "responseReset",
                              "snapCreate", "snapRetain", "snapState", "snapBudget", "snapStats",
                              "snapNamed", "snapOwned", "snapTailRole", "snapNoSummary", "snapPendingCount",
                              "snapPendingName", "snapReadPath", "snapRender", "snapReplace", "snapReject",
                              "restoreOptions", "restoreEmpty", "restoreInitial", "restoreSnapshot", "restoreCombined",
                              "restoreLimit", "restoreTimeout", "restoreCancel", "restoreTorn", "journalName", "storageError",
                              "compactIdle", "compactReject", "compactBudget", "compactClose", "compactAbort",
                              "compactEstimate", "compactPrompt", "compactUsage", "compactQuality", "compactEvaluate",
                              "compactNormalize", "compactSkip", "normalizedLength", "normalizedCheck", "compactRetry",
                              "compactCommit", "compactString", "compactTruncate",
                              "boundOpen", "boundAgain", "boundReplace", "boundForward", "boundRefuse",
                              "boundActive", "boundBranch", "emptyDispatch", "emptyComplete", "emptySend",
                              "boundDeadline", "viewOne", "copyOne", "viewLarge", "copyLarge",
                              "viewRepeat", "viewTwo", "viewReject", "viewReplace",
                              "plainCount", "viewCount", "twoViewCount",
                              "runPolicy", "runUnbound", "runEmpty", "runLate", "runListError",
                              "runExecuteError", "runText", "runImage",
                              "hookEmpty", "hookInstall", "hookAll", "hookReplace", "hookEvent", "hookStats",
                              "hookKeep", "hookSkip", "hookRewrite", "hookTail", "hookRefuse", "hookFork",
                              "opsDefaults", "opsEmpty", "opsInstall", "opsAll", "opsReplace", "opsSkip",
                              "opsPlan", "opsSerialize", "opsPrompt", "opsReject", "opsCommit", "opsAuto",
                              "testOpen", "testSet", "testSwap", "testForward", "testFork", "testRebind",
                              "testBusy", "testTimeout", "testRead", "testComplete", "testSend", "testText", "testTools"),
             "xllm-session-loopback": ("boundDispatch", "boundComplete", "boundSend", "runLoop", "runPause", "testProxy",
                                      "streamDispatch", "streamComplete", "streamSend", "streamRounds"),
             "xllm-session-files": ("saveFile", "loadFile", "recoverFile", "attachJournal",
                                    "flushFile", "checkpointFile")}


def measure(xl, out, workload, mode, pairs, warm):
    package = "xllm-session" if workload.startswith("xllm-session") else "xllm"
    peers = PRODUCTS if package == "xllm-session" else ("xllm",)
    check_installed(xl.parent / "extlibs", peers)
    bench = BINDINGS / package / "bench"
    measure_installed(xl, out, workload, mode, pairs, warm, source=bench / "workload.xl",
                      reference=bench / "reference.c", peers=peers, scenarios=WORKLOADS[workload])


if __name__ == "__main__":
    run_cli(__doc__, WORKLOADS, "xllm", measure)

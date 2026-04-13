import time
import json
from pathlib import Path
import os

def getTimeInMs(startTime, endTime):
    returnTime = (endTime - startTime) * 1000
    return f"{returnTime:.2f}"

def get_tree_depth(root: Path):
    max_depth = 0
    for dirpath, dirnames, filenames in os.walk(root):
        # Compute depth relative to root
        rel_depth = len(Path(dirpath).relative_to(root).parts)
        if rel_depth > max_depth:
            max_depth = rel_depth
    return max_depth

def parse_dist_params(degree_mode="low_degree", filetype_mode="default", file_ext_mode="default", permissions_mode="default", size_mode="default"):
    
    # Load JSON from file
    with open("dists/params.json", 'r') as f:
        params = json.load(f)

    # Degree
    degree_distr = {int(k): v for k, v in params["degree"][degree_mode].items()}
    # File type
    fileType_distr = {k: v for k, v in params["type"][filetype_mode].items()}
    # Extensions
    fileExt_distr = {k: v for k, v in params["filetypes"][file_ext_mode].items()}
    # Permissions
    permissions_distr = {int(k, 8): v for k, v in params["permissions"][permissions_mode].items()}
    # Sizes
    size_distr = {k: v for k, v in params["size"][size_mode].items()}

    return degree_distr, fileType_distr, fileExt_distr, permissions_distr, size_distr


def parse_edit_params(edit_mode="default"):

    # Load JSON from file
    with open("dists/params.json", 'r') as f:
        params = json.load(f)

    # Degree
    modify_dist = {k: v for k, v in params["modify"][edit_mode].items()}

    return modify_dist


def get_available_distributions():
    """
    Load params.json and return all available distribution options for each category.

    Returns:
        dict: A dictionary mapping each distribution category to its available options.
              Example: {"degree": ["default", "high_degree", ...], ...}
    """
    # Load JSON from file
    with open("dists/params.json", 'r') as f:
        params = json.load(f)

    available = {}

    # Extract keys for each distribution category
    if "degree" in params:
        available["degree"] = list(params["degree"].keys())

    if "filetypes" in params:
        available["filetypes"] = list(params["filetypes"].keys())

    if "permissions" in params:
        available["permissions"] = list(params["permissions"].keys())

    if "size" in params:
        available["size"] = list(params["size"].keys())

    if "type" in params:
        available["type"] = list(params["type"].keys())

    if "modify" in params:
        available["modify"] = list(params["modify"].keys())

    return available
